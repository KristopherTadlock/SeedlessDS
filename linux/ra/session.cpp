#include "session.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <fstream>
#include <mutex>
#include <optional>
#include <thread>

#include <unistd.h>

#include "main_thread.h"
#include "model/prefs_file.h"
#include "pictures.h"
#include "ra.h"
#include "ra_core.h"
#include "rc_client.h"
#include "seedlessds/nds.h"
#include "sound.h"
#include "ui.h"
#include "worker.h"

namespace ra {

using Clock = std::chrono::steady_clock;
using std::chrono::milliseconds;

static constexpr uint32_t CONSOLE_NINTENDO_DS = 18;
static constexpr uint32_t MAIN_RAM = 0x400000;
static constexpr int ENTRIES = 25;
// The core loads a state or resets at the end of a frame and does not say when.
// Until then the memory belongs to two moments and is not looked at.
static constexpr int HOLD_FRAMES = 3;
// A client that is busy, with a list for example, makes up for so many frames.
static constexpr int MOST_FRAMES = 10;
static constexpr milliseconds ANSWER_MS{ 15 }, IDLE_MS{ 1000 };
static constexpr auto PRESENCE_EVERY = std::chrono::seconds(3);
// The end: for an unlock that is on its way, for the whole client, for files.
// main.c's guard waits 1500 ms for all of it.
static constexpr milliseconds UNLOCK_MS{ 300 }, CLIENT_MS{ 800 };
static constexpr int FILES_MS = 200;

namespace {

struct Pending {
    enum { NOTHING, RESET, PROGRESS } what = NOTHING;
    bool ready = false;         // the file is read
    std::string data;           // empty: there is none
};

// It stays for ever: a thread that hangs in a system call may still have it.
struct Session {
    // --- the main thread's ---
    bool loaded = false;        // the files
    Settings settings;
    Login login;
    std::string rom;            // empty before the game runs
    std::thread thread;
    bool running = false;
    unsigned shown_pictures = 0;
    int sign_outs = 0;
    std::string title;          // for ra_game_title()

    // --- from the main thread to the client's ---
    std::mutex mutex;
    std::condition_variable wake, over;
    std::deque<std::function<void()>> jobs;
    int frames = 0;
    bool quit = false, ended = false;
    std::atomic<bool> memory_gone{ false };
    std::mutex frame_mutex;     // held while the game's memory is looked at
    int hold = 0;               // with it: frames to leave out
    int lists = 0;

    // --- back ---
    std::atomic<bool> news{ false }, wants_frames{ false };
    std::atomic<unsigned> version{ 1 }, account{ 1 };
    std::mutex state_mutex;
    State state;
    std::vector<Notice> notices;

    Worker files;
};
Session &s = *new Session;

// --- the client's thread only ---
struct Client {
    Settings settings;
    std::string host, rom, agent, presence;
    Login login;
    bool signed_in = false, signing_in = false, by_token = false;
    bool game_asked = false, game_known = false;
    bool lists = false;
    int nonce = 0, sign_outs = 0;
    int open = 0, unlocks = 0;      // requests under way, and those with an unlock
    int last_status = 0;
    bool stopping = false;
    std::vector<void *> refused;    // requests that were not made
    std::vector<std::function<void(int, std::string)>> refused_pictures;
    Pending pending;
    // signing in and loading the game, when there was no answer
    enum { NO_RETRY, RETRY_LOGIN, RETRY_GAME } retry = NO_RETRY;
    Clock::time_point retry_at;
    int retries = 0;
    Clock::time_point idle_at, presence_at;
};
Client *c;

}

static void log(const char *format, const std::string &text = "")
{
    fprintf(stderr, "seedlessds: achievements: ");
    fprintf(stderr, format, text.c_str());
    fputc('\n', stderr);
}

// --- what the client's thread gives away ---

static void publish(const std::function<void(State &)> &change, bool account = false)
{
    std::lock_guard lock(s.state_mutex);
    change(s.state);
    s.version++;
    if (account)
        s.account++;
    s.news = true;
}

static void notice(Notice item)
{
    std::lock_guard lock(s.state_mutex);
    s.notices.push_back(std::move(item));
    s.news = true;
}

// For the client's thread: only that one knows whether a list is shown.
static void no_game(State &state)
{
    state.title.clear();
    state.picture.clear();
    state.total = state.unlocked = 0;
    state.has_leaderboards = false;
    // An open screen waits for a list: an empty one says that there is none.
    state.achievements = c->lists ? std::make_shared<const std::vector<Bucket>>() : nullptr;
    state.leaderboards = c->lists ? std::make_shared<const std::vector<LeaderboardBucket>>() : nullptr;
    state.entries = nullptr;
    state.entries_failed = false;
}

// --- lines of ra_core.h ---

static std::vector<std::string> fields(const char *line)
{
    std::vector<std::string> out(1);
    for (; *line != 0; line++) {
        if (*line == '\x1f')
            out.emplace_back();
        else
            out.back() += *line;
    }
    return out;
}

static int number(const std::string &text) { return atoi(text.c_str()); }

static void read_summary()
{
    char text[512];
    const char *line = ra_core_game_summary(text, sizeof text);
    if (line == nullptr)
        return;
    const std::vector<std::string> f = fields(line);
    if (f.size() < 5)
        return;
    const int score = static_cast<int>(ra_core_score()), hardcore = static_cast<int>(ra_core_hardcore_score());
    publish([&](State &state) {
        state.total = number(f[2]);
        state.unlocked = number(f[3]);
        state.score = score;
        state.hardcore_score = hardcore;
    }, true);
}

static void read_achievements()
{
    if (!c->lists)
        return;
    auto buckets = std::make_shared<std::vector<Bucket>>();
    ra_lines_t *lines = c->signed_in ? ra_core_achievements(c->settings.unofficial
        ? RC_CLIENT_ACHIEVEMENT_CATEGORY_CORE_AND_UNOFFICIAL : RC_CLIENT_ACHIEVEMENT_CATEGORY_CORE,
        RC_CLIENT_ACHIEVEMENT_LIST_GROUPING_PROGRESS) : nullptr;
    for (uint32_t i = 0; lines != nullptr && i < lines->count; i++) {
        std::vector<std::string> f = fields(lines->lines[i]);
        if (f.size() < 10)
            continue;
        const int type = number(f[0]);
        auto bucket = std::find_if(buckets->begin(), buckets->end(), [&](const Bucket &b) { return b.type == type; });
        if (bucket == buckets->end())
            bucket = buckets->insert(bucket, Bucket{ type, f[1], {} });
        // rcheevos has percents already, and ra_core.c gives the app a hundred
        // times that, so that it draws no progress. Here it is drawn.
        const int percent = number(f[8]) / 100;
        bucket->achievements.push_back({ number(f[2]), f[3], f[4], number(f[5]), number(f[6]), f[7], percent, f[9] });
    }
    ra_core_free_lines(lines);
    publish([&](State &state) { state.achievements = buckets; });
}

static void read_leaderboards()
{
    const bool some = c->signed_in && ra_core_has_leaderboards();
    std::shared_ptr<std::vector<LeaderboardBucket>> buckets;
    if (c->lists) {
        buckets = std::make_shared<std::vector<LeaderboardBucket>>();
        ra_lines_t *lines = some ? ra_core_leaderboards(RC_CLIENT_LEADERBOARD_LIST_GROUPING_TRACKING) : nullptr;
        for (uint32_t i = 0; lines != nullptr && i < lines->count; i++) {
            std::vector<std::string> f = fields(lines->lines[i]);
            if (f.size() < 7)
                continue;
            const int type = number(f[0]);
            auto bucket = std::find_if(buckets->begin(), buckets->end(),
                                       [&](const LeaderboardBucket &b) { return b.type == type; });
            if (bucket == buckets->end())
                bucket = buckets->insert(bucket, LeaderboardBucket{ type, f[1], {} });
            bucket->leaderboards.push_back({ number(f[2]), f[3], f[4], number(f[5]), f[6] });
        }
        ra_core_free_lines(lines);
    }
    publish([&](State &state) {
        state.has_leaderboards = some;
        state.leaderboards = buckets;
    });
}

// --- signing in and loading the game ---

// The app gives up for the whole game when there is no answer; a handheld is
// often still looking for its network when the game starts.
static void retry_later(decltype(Client::retry) what)
{
    const bool no_answer = c->last_status == 0 || c->last_status == 429 || c->last_status >= 500;
    if (!no_answer)
        return;
    c->retry = what;
    c->retry_at = Clock::now() + std::chrono::seconds(std::min(15 << std::min(c->retries, 3), 120));
    c->retries++;
    if (what == Client::RETRY_GAME)
        c->game_asked = false;
}

static void load_game()
{
    if (!c->signed_in || !c->settings.enabled || c->rom.empty() || c->game_asked)
        return;
    c->game_asked = true;
    c->retry = Client::NO_RETRY;
    ra_core_load_path(CONSOLE_NINTENDO_DS, c->rom.c_str());
}

static void token_login()
{
    if (c->signed_in || c->signing_in || !c->login)
        return;
    c->signing_in = c->by_token = true;
    c->retry = Client::NO_RETRY;
    publish([](State &state) {
        if (!state.signed_in)
            state.status = State::RESUMING;
    }, true);
    ra_core_login_token(c->login.user.c_str(), c->login.token.c_str());
}

static void on_login(int result, const char *problem)
{
    c->signing_in = false;
    if (c->stopping)
        return;
    if (result != RC_OK) {
        const std::string words = problem != nullptr ? problem : "";
        log("signing in did not work: %s", words);
        c->signed_in = false;
        publish([&](State &state) {
            state.signed_in = false;
            state.status = State::FAILED;
            state.problem = words;
        }, true);
        if (c->by_token)
            retry_later(Client::RETRY_LOGIN);
        return;
    }
    c->signed_in = true;
    c->retries = 0;
    const char *user = ra_core_username(), *token = ra_core_token();
    c->login = { user != nullptr ? user : "", token != nullptr ? token : "" };
    char text[256];
    const char *avatar = ra_core_avatar(text, sizeof text);
    publish([&](State &state) {
        state.signed_in = true;
        state.status = State::NONE;
        state.user = c->login.user;
        state.avatar = avatar != nullptr ? avatar : "";
        state.score = static_cast<int>(ra_core_score());
        state.hardcore_score = static_cast<int>(ra_core_hardcore_score());
    }, true);
    Notice item{ Notice::SIGNED_IN };
    item.title = c->login.user;
    item.text = c->login.token;
    item.id = c->sign_outs;
    notice(std::move(item));
    log("signed in");
    load_game();
}

static void apply_pending();

static void on_load(int result, const char *problem)
{
    if (c->stopping)
        return;
    char text[512];
    const char *line = result == RC_OK ? ra_core_game_summary(text, sizeof text) : nullptr;
    const std::vector<std::string> f = fields(line != nullptr ? line : "");
    if (f.size() < 5) {
        log("none for this game: %s", problem != nullptr ? problem : "no set");
        publish(no_game);
        if (result != RC_OK)
            retry_later(Client::RETRY_GAME);
        return;
    }
    c->game_known = true;
    c->retries = 0;
    s.wants_frames = true;
    publish([&](State &state) {
        state.title = f[0];
        state.picture = f[4];
        state.total = number(f[2]);
        state.unlocked = number(f[3]);
    });
    log("the game is known: %s", f[2] + " achievements, " + f[3] + " unlocked");
    notice({ Notice::WELCOME });
    {
        std::lock_guard lock(s.frame_mutex);
        if (s.hold == 0)
            apply_pending(); // the game started with a state
    }
    read_achievements();
    read_leaderboards();
}

// --- events ---

static void on_event(int type, int id, int points, const char *title, const char *description, const char *badge)
{
    if (c->stopping)
        return;
    Notice item{};
    item.id = id;
    item.points = points;
    item.title = title != nullptr ? title : "";
    item.text = description != nullptr ? description : "";
    item.picture = badge != nullptr ? badge : "";
    switch (type) {
    case RC_CLIENT_EVENT_ACHIEVEMENT_TRIGGERED:
        log("unlocked: %s", item.title);
        item.kind = Notice::CHALLENGE_OVER;
        item.points = 1;
        notice(item);
        item.points = points;
        item.kind = Notice::UNLOCK;
        if (c->settings.notifications)
            notice(item);
        if (c->settings.sound)
            play_unlock();
        read_summary();
        read_achievements();
        break;
    case RC_CLIENT_EVENT_ACHIEVEMENT_CHALLENGE_INDICATOR_SHOW:
        item.kind = Notice::CHALLENGE;
        notice(item);
        break;
    case RC_CLIENT_EVENT_ACHIEVEMENT_CHALLENGE_INDICATOR_HIDE:
        item.kind = Notice::CHALLENGE_OVER;
        item.points = 0;
        notice(item);
        break;
    case RC_CLIENT_EVENT_ACHIEVEMENT_PROGRESS_INDICATOR_SHOW:
    case RC_CLIENT_EVENT_ACHIEVEMENT_PROGRESS_INDICATOR_UPDATE:
        item.kind = Notice::PROGRESS;
        notice(item);
        break;
    case RC_CLIENT_EVENT_ACHIEVEMENT_PROGRESS_INDICATOR_HIDE:
        item.kind = Notice::PROGRESS_OVER;
        notice(item);
        break;
    case RC_CLIENT_EVENT_GAME_COMPLETED:
        log("all of them are unlocked");
        item.kind = Notice::MASTERY;
        notice(item);
        break;
    case RC_CLIENT_EVENT_SUBSET_COMPLETED:
        item.kind = Notice::MASTERY;
        item.subset = true;
        notice(item);
        break;
    case RC_CLIENT_EVENT_SERVER_ERROR:
        log("the server refuses: %s", item.text);
        break;
    case RC_CLIENT_EVENT_DISCONNECTED:
        log("offline, unlocks wait");
        break;
    case RC_CLIENT_EVENT_RECONNECTED:
        log("online again, no unlock waits");
        break;
    default:
        break;
    }
}

static void on_leaderboard(int type, int id, int tracker, int rank, int total, const char *title, const char *value,
                           const char *)
{
    if (c->stopping)
        return;
    Notice item{};
    item.id = tracker;
    item.rank = rank;
    item.total = total;
    item.title = title != nullptr ? title : "";
    item.text = value != nullptr ? value : "";
    switch (type) {
    case RC_CLIENT_EVENT_LEADERBOARD_TRACKER_SHOW:
    case RC_CLIENT_EVENT_LEADERBOARD_TRACKER_UPDATE:
        item.kind = Notice::TRACKER;
        break;
    case RC_CLIENT_EVENT_LEADERBOARD_TRACKER_HIDE:
        item.kind = Notice::TRACKER_OVER;
        break;
    case RC_CLIENT_EVENT_LEADERBOARD_FAILED:
        item.kind = Notice::FAILED_ATTEMPT;
        break;
    case RC_CLIENT_EVENT_LEADERBOARD_SCOREBOARD:
        item.id = id;
        item.kind = Notice::SCOREBOARD;
        break;
    default:
        return;
    }
    notice(item);
}

static void on_entries(int nonce, int result, int user_index, int, const ra_lines_t *lines, const char *problem)
{
    if (c->stopping || nonce != c->nonce)
        return; // of a board that is closed
    auto entries = std::make_shared<std::vector<Entry>>();
    for (uint32_t i = 0; lines != nullptr && i < lines->count; i++) {
        std::vector<std::string> f = fields(lines->lines[i]);
        if (f.size() >= 5)
            entries->push_back({ number(f[0]), f[1], f[2], static_cast<int>(i) == user_index, f[4] });
    }
    publish([&](State &state) {
        state.entries = entries;
        state.entries_failed = result != RC_OK;
        state.entries_problem = result != RC_OK && problem != nullptr ? problem : "";
    });
}

// --- the network ---

static void on_answer(const ra_answer_t *answer, void *handle)
{
    c->open--;
    c->last_status = answer->status;
    if (c->stopping && answer->status == 0)
        ra_core_answer(handle, RA_CORE_CANCELLED, "cancelled", 9);
    else
        ra_core_answer(handle, answer->status, answer->body, answer->size);
}

static void on_unlock_answer(const ra_answer_t *answer, void *handle)
{
    c->unlocks--;
    on_answer(answer, handle);
}

static int on_server_call(void *handle, const char *url, const char *post_data, const char *content_type)
{
    // not answered from here: the client is in the middle of something
    if (c->stopping) {
        c->refused.push_back(handle);
        return 1;
    }
    const bool unlock = post_data != nullptr && strncmp(post_data, "r=awardachievement&", 19) == 0;
    const ra_request_t request = { url, post_data, content_type, c->agent.c_str() };
    c->open++;
    c->unlocks += unlock;
    ra_http->request(&request, unlock ? on_unlock_answer : on_answer, handle);
    return 1;
}

void get(const std::string &url, std::function<void(int, std::string)> done)
{
    if (c->stopping) {
        c->refused_pictures.push_back(std::move(done));
        return;
    }
    const ra_request_t request = { url.c_str(), nullptr, nullptr, c->agent.c_str() };
    c->open++;
    ra_http->request(&request, [](const ra_answer_t *answer, void *user) {
        std::unique_ptr<std::function<void(int, std::string)>> call(static_cast<std::function<void(int, std::string)> *>(user));
        c->open--;
        (*call)(answer->status, std::string(answer->body != nullptr ? answer->body : "", answer->size));
    }, new std::function<void(int, std::string)>(std::move(done)));
}

// --- the game's memory ---

static uint32_t read_memory(uint32_t address, uint8_t *buffer, uint32_t size)
{
    const uint8_t *ram = s.memory_gone ? nullptr : static_cast<const uint8_t *>(nds_main_ram(app_core()));
    if (ram == nullptr || address >= MAIN_RAM)
        return 0;
    size = std::min(size, MAIN_RAM - address);
    memcpy(buffer, ram + address, size);
    return size;
}

// with frame_mutex
static void apply_pending()
{
    if (c->pending.what == Pending::NOTHING || !c->game_known)
        return;
    if (c->pending.what == Pending::PROGRESS && !c->pending.ready) {
        s.hold = 1; // the card is slow
        return;
    }
    if (c->pending.what == Pending::RESET) {
        ra_core_reset();
        notice({ Notice::RUNTIME_OVER });
    } else {
        const std::string &data = c->pending.data;
        // without a file, or with one that does not fit, all of them start again
        if (data.empty() || ra_core_load_progress(reinterpret_cast<const uint8_t *>(data.data()), data.size()) != RC_OK)
            ra_core_load_progress(nullptr, 0);
    }
    c->pending = {};
}

static void do_frame()
{
    std::lock_guard lock(s.frame_mutex);
    if (s.hold > 0) {
        if (--s.hold == 0)
            apply_pending();
        return;
    }
    ra_core_frame();
}

static void read_presence()
{
    char text[256];
    const char *now = c->settings.show_rich_presence && c->game_known ? ra_core_rich_presence(text, sizeof text) : nullptr;
    const std::string presence = now != nullptr ? now : "";
    if (presence == c->presence)
        return;
    c->presence = presence;
    Notice item{ Notice::PRESENCE };
    item.text = presence;
    notice(std::move(item));
}

// --- the client from its start to its end ---

static void start_client()
{
    static const ra_core_callbacks_t callbacks = {
        read_memory, on_server_call, on_login, on_load, on_event, on_leaderboard, on_entries,
    };
    if (!ra_core_create(&callbacks))
        return;
    char clause[128];
    const char *client = ra_core_user_agent(clause, sizeof clause);
    c->agent = std::string("SeedlessDS/1.0.1 ") + (client != nullptr ? client : "rcheevos");
    ra_core_set_host(c->host.empty() ? nullptr : c->host.c_str());
    ra_core_set_toggles(c->settings.spectator, c->settings.unofficial, c->settings.encore);
}

static void answer_refused()
{
    std::vector<void *> handles = std::move(c->refused);
    c->refused.clear();
    for (void *handle : handles)
        ra_core_answer(handle, RA_CORE_CANCELLED, "cancelled", 9);
    std::vector<std::function<void(int, std::string)>> pictures = std::move(c->refused_pictures);
    c->refused_pictures.clear();
    for (const auto &done : pictures)
        done(0, "");
}

// Every request gets an answer before the client goes: rcheevos frees what
// belongs to it there.
static void stop_client()
{
    const Clock::time_point end = Clock::now() + UNLOCK_MS;
    while (c->unlocks > 0 && Clock::now() < end) {
        std::this_thread::sleep_for(milliseconds(5));
        ra_http->done();
    }
    c->stopping = true;
    stop_pictures();
    ra_http->cancel_all();
    for (int i = 0; i < 100 && (c->open > 0 || !c->refused.empty() || !c->refused_pictures.empty()); i++) {
        ra_http->done();
        answer_refused();
    }
    if (c->open == 0)
        ra_core_destroy();
    c->signed_in = c->signing_in = c->game_asked = c->game_known = c->stopping = false;
    c->retry = Client::NO_RETRY;
    c->pending = {};
    c->presence.clear();
    s.wants_frames = false;
}

static void work()
{
    start_client();
    for (;;) {
        std::deque<std::function<void()>> jobs;
        int frames;
        bool quit;
        {
            std::unique_lock lock(s.mutex);
            auto some = [] { return s.quit || !s.jobs.empty() || s.frames > 0; };
            if (c->open > 0)
                s.wake.wait_for(lock, ANSWER_MS, some);
            else if (c->signed_in || c->retry != Client::NO_RETRY)
                s.wake.wait_for(lock, IDLE_MS, some);
            else
                s.wake.wait(lock, some);
            jobs.swap(s.jobs);
            frames = std::min(s.frames, MOST_FRAMES);
            s.frames = 0;
            quit = s.quit;
        }
        for (std::function<void()> &job : jobs)
            job();
        jobs.clear();
        if (quit)
            break;
        for (int i = 0; i < frames; i++)
            do_frame();
        if (c->open > 0)
            ra_http->done();
        const Clock::time_point now = Clock::now();
        if (frames > 0) {
            c->idle_at = now + IDLE_MS;
        } else if (c->signed_in && now >= c->idle_at) {
            ra_core_idle();
            c->idle_at = now + IDLE_MS;
        }
        if (now >= c->presence_at) {
            read_presence();
            c->presence_at = now + PRESENCE_EVERY;
        }
        if (c->retry != Client::NO_RETRY && now >= c->retry_at) {
            const auto what = c->retry;
            c->retry = Client::NO_RETRY;
            if (what == Client::RETRY_LOGIN)
                token_login();
            else
                load_game();
        }
    }
    stop_client();
    std::lock_guard lock(s.mutex);
    s.ended = true;
    s.over.notify_all();
}

// --- the main thread ---

static void send(std::function<void()> job)
{
    std::lock_guard lock(s.mutex);
    s.jobs.push_back(std::move(job));
    s.wake.notify_one();
}

bool post(std::function<void()> job)
{
    std::lock_guard lock(s.mutex);
    if (!s.running || s.quit)
        return false;
    s.jobs.push_back(std::move(job));
    s.wake.notify_one();
    return true;
}

void post_file_job(std::function<void()> job)
{
    static std::mutex mutex;
    std::lock_guard lock(mutex);
    s.files.post(std::move(job));
}

static void load_files()
{
    if (s.loaded)
        return;
    s.loaded = true;
    s.settings = load_settings(app_prefs_folder());
    s.login = load_login(app_home());
}

static void start_thread()
{
    if (s.running)
        return;
    delete c;
    c = new Client;
    c->settings = s.settings;
    c->host = load_host(app_prefs_folder());
    c->rom = s.rom;
    c->login = s.login;
    c->lists = s.lists > 0;
    c->sign_outs = s.sign_outs;
    s.jobs.clear();
    s.quit = s.ended = s.memory_gone = false;
    s.frames = s.hold = 0;
    s.thread = std::thread(work);
    std::lock_guard lock(s.mutex);
    s.running = true;
}

const Settings &settings()
{
    load_files();
    return s.settings;
}

bool change_settings(const Settings &changed)
{
    load_files();
    const bool before = s.settings.enabled;
    s.settings = changed;
    const bool saved = save_settings(app_prefs_folder(), changed);
    if (changed.enabled && s.login)
        start_thread();
    if (!s.running)
        return saved;
    send([changed, before] {
        c->settings = changed;
        ra_core_set_toggles(changed.spectator, changed.unofficial, changed.encore);
        c->presence_at = {};
        if (changed.enabled) {
            token_login();
            load_game();
        } else if (before) {
            // A new client: the old one's requests may belong to its game.
            stop_client();
            start_client();
            publish(no_game);
            notice({ Notice::GAME_OVER });
        }
    });
    return saved;
}

State state()
{
    std::lock_guard lock(s.state_mutex);
    return s.state;
}

unsigned version() { return s.version; }
unsigned account_version() { return s.account; }

void resume()
{
    load_files();
    if (!s.login)
        return;
    start_thread();
    send(token_login);
}

void sign_in(const std::string &user, std::string password)
{
    load_files();
    start_thread();
    send([user, password]() mutable {
        if (!c->signed_in && !c->signing_in) {
            c->signing_in = true;
            c->by_token = false;
            c->retry = Client::NO_RETRY;
            publish([](State &state) { state.status = State::SIGNING_IN; }, true);
            ra_core_login_password(user.c_str(), password.c_str());
        }
        wipe(password);
    });
    wipe(password);
}

void sign_out()
{
    load_files();
    delete_login(app_home());
    wipe(s.login.token);
    s.login = {};
    s.sign_outs++; // an answer that is on its way does not count any more
    if (!s.running)
        return;
    send([] {
        c->sign_outs++;
        stop_client();
        wipe(c->login.token);
        c->login = {};
        start_client();
        publish([](State &state) { state = {}; }, true);
        notice({ Notice::GAME_OVER });
    });
}

// --- lists ---

Lists::Lists()
{
    s.lists++;
    if (s.running)
        send([] { c->lists = true; });
}

Lists::~Lists()
{
    if (--s.lists > 0)
        return;
    if (s.running)
        send([] {
            c->lists = false;
            c->nonce++;
            publish([](State &state) {
                state.achievements = nullptr;
                state.leaderboards = nullptr;
                state.entries = nullptr;
            });
        });
    forget_pictures();
}

void refresh_achievements()
{
    if (s.running)
        send([] {
            read_summary();
            read_achievements();
        });
}

void refresh_leaderboards()
{
    if (s.running)
        send(read_leaderboards);
}

void fetch_entries(int leaderboard, bool around_user)
{
    {
        std::lock_guard lock(s.state_mutex);
        s.state.entries = nullptr;
        s.state.entries_failed = false;
        s.version++;
    }
    if (s.running)
        send([=] {
            // once more, for an answer that came in between
            c->nonce++;
            publish([](State &state) {
                state.entries = nullptr;
                state.entries_failed = false;
            });
            ra_core_fetch_entries(static_cast<uint32_t>(leaderboard), ENTRIES, around_user, c->nonce);
        });
}

// --- save states ---

static std::string progress_path(int slot)
{
    char name[600], path[4096];
    snprintf(name, sizeof name, "savestates/%s_%d.ra", app_game(), slot);
    return app_user_file(name, path, sizeof path) == 0 ? path : "";
}

// Lets go of the memory for the next frames: when this returns, nothing looks
// at it. A load that then does not happen costs nothing but these frames.
static void hold_frames()
{
    std::lock_guard lock(s.frame_mutex);
    s.hold = HOLD_FRAMES;
}

static void before_state_load()
{
    if (s.running)
        hold_frames();
}

static void after_state_load(int slot)
{
    const std::string path = progress_path(slot);
    if (!s.running)
        return;
    hold_frames();
    send([] { c->pending = { Pending::PROGRESS, false, "" }; });
    post_file_job([path] {
        std::ifstream file(path, std::ios::binary);
        std::string data{ std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>() };
        post([data = std::move(data)] {
            if (c->pending.what == Pending::PROGRESS) {
                c->pending.data = data;
                c->pending.ready = true;
                std::lock_guard lock(s.frame_mutex);
                if (s.hold == 0)
                    apply_pending();
            }
        });
    });
}

static void after_state_save(int slot)
{
    const std::string path = progress_path(slot);
    if (path.empty())
        return;
    if (!s.running) {
        // that of an older state in this slot is wrong now
        unlink(path.c_str());
        return;
    }
    send([path] {
        std::string data(c->game_known ? ra_core_progress_size() : 0, '\0');
        if (!data.empty() && ra_core_save_progress(reinterpret_cast<uint8_t *>(data.data()), data.size()) != RC_OK)
            data.clear();
        post_file_job([path, data = std::move(data)] {
            if (data.empty())
                unlink(path.c_str());
            else
                write_file(path, data);
        });
    });
}

static void state_deleted(int slot)
{
    const std::string path = progress_path(slot);
    if (!path.empty())
        post_file_job([path] { unlink(path.c_str()); });
}

static void after_reset()
{
    if (!s.running)
        return;
    hold_frames();
    send([] { c->pending = { Pending::RESET, true, "" }; });
}

// --- the program ---

static void start(const char *rom)
{
    load_files();
    s.rom = rom;
    if (s.running) {
        send([rom = s.rom] {
            c->rom = rom;
            load_game();
        });
    } else if (s.settings.enabled) {
        resume();
    }
}

static void take_news()
{
    std::vector<Notice> notices;
    {
        std::lock_guard lock(s.state_mutex);
        notices.swap(s.notices);
    }
    for (Notice &item : notices) {
        if (item.kind == Notice::SIGNED_IN) {
            if (item.id == s.sign_outs && (item.title != s.login.user || item.text != s.login.token)) {
                s.login = { item.title, item.text };
                save_login(app_home(), s.login);
            }
            wipe(item.text);
        } else {
            layer_notice(item);
        }
    }
}

static void each_frame()
{
    if (!s.running)
        return;
    if (s.news.exchange(false))
        take_news();
    if (s.shown_pictures != pictures_version()) {
        s.shown_pictures = pictures_version();
        app_redraw();
    }
    if (s.wants_frames && !ui_is_open()) {
        std::lock_guard lock(s.mutex);
        s.frames++;
        s.wake.notify_one();
    }
}

static void stop()
{
    if (s.running) {
        std::unique_lock lock(s.mutex);
        s.quit = true;
        s.wake.notify_one();
        const bool ended = s.over.wait_for(lock, CLIENT_MS, [] { return s.ended; });
        s.running = false;
        lock.unlock();
        s.memory_gone = true;
        if (ended) {
            s.thread.join();
        } else {
            // It reads a slow card or waits for a device. It must not touch the
            // game's memory any more, and the program ends without it.
            log("the client does not end");
            s.thread.detach();
            std::this_thread::sleep_for(milliseconds(2));
        }
        take_news(); // a token that has just come
    }
    s.files.stop(FILES_MS);
    layer_stop();
    settings_rows_stop();
    forget_pictures();
    s.loaded = false;
    wipe(s.login.token);
    s.login = {};
    s.rom.clear();
    std::lock_guard lock(s.state_mutex);
    s.state = {};
    s.version++;
    s.account++;
}

}

extern "C" {
void ra_start(const char *rom) { ra::start(rom); }
void ra_stop(void) { ra::stop(); }
void ra_before_state_load(void) { ra::before_state_load(); }
void ra_after_state_load(int slot) { ra::after_state_load(slot); }
void ra_after_state_save(int slot) { ra::after_state_save(slot); }
void ra_state_deleted(int slot) { ra::state_deleted(slot); }
void ra_after_reset(void) { ra::after_reset(); }

void ra_frame(void)
{
    ra::each_frame();
    ra::settings_rows_frame();
}

const char *ra_game_title(void)
{
    ra::s.title = ra::state().title;
    return ra::s.title.empty() ? nullptr : ra::s.title.c_str();
}

int ra_has_leaderboards(void) { return ra::state().has_leaderboards; }

int ra_counts(int *earned, int *total)
{
    const ra::State state = ra::state();
    *earned = state.unlocked;
    *total = state.total;
    return !state.title.empty() && state.total > 0;
}
}
