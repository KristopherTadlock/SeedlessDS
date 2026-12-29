// RetroAchievements from the account to the pop-ups: all of ra/ and rcheevos'
// client are real, the server is fake_http.cpp and the game a few bytes.
#include <atomic>
#include <chrono>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <future>

#include <sys/stat.h>

#include "account.h"
#include "fake_http.h"
#include "harness.h"
#include "main_thread.h"
#include "seedlessds/nds.h"
#include "session.h"

namespace fs = std::filesystem;
using Clock = std::chrono::steady_clock;

static std::string home;
static std::atomic<int> sounds;     // that were played
static uint8_t *const ram = new uint8_t[0x400000];

extern "C" {
void *nds_main_ram(nds_t *) { return ram; }
unsigned audio_rate(void) { return 44100; }
void audio_add(const int16_t *samples, size_t count) { sounds += samples != nullptr && count > 10000; }
const char *app_home(void) { return home.c_str(); }

const char *app_prefs_folder(void)
{
    static std::string path;
    path = home + "/shared_prefs";
    return path.c_str();
}

int app_user_file(const char *name, char *path, size_t size)
{
    snprintf(path, size, "%s/%s", home.c_str(), name);
    return 0;
}
}

// --- helpers ---

static double seconds_since(Clock::time_point time) { return std::chrono::duration<double>(Clock::now() - time).count(); }

// What the main loop does, until something is there.
template <typename Condition>
static bool wait_until(Condition condition, double seconds = 5)
{
    const auto began = Clock::now();
    do {
        ra_frame();
        frame();
        if (condition())
            return true;
        SDL_Delay(2);
    } while (seconds_since(began) < seconds);
    std::cerr << "waited for nothing; on the screen: " << screen_texts() << "\n";
    return false;
}
#define WAIT(condition) CHECK(wait_until([&] { return (condition); }))

// The client has done everything that it was told.
static void settle()
{
    for (int i = 0; i < 2; i++) { // the first may come with frames that are still to be done
        std::promise<void> promise;
        if (!ra::post([&] { promise.set_value(); }))
            return;
        promise.get_future().wait();
    }
}

static void game_frames(int count)
{
    for (int i = 0; i < count; i++) {
        ra_frame();
        settle();
    }
}

static std::string read(const std::string &path)
{
    std::ifstream file(path, std::ios::binary);
    return { std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>() };
}

static bool on_disk(const std::string &text)
{
    for (const fs::directory_entry &entry : fs::recursive_directory_iterator(home))
        if (entry.is_regular_file() && read(entry.path()).find(text) != std::string::npos)
            return true;
    return false;
}

static std::string progress_file(int slot) { return home + "/savestates/" + fake.game + "_" + std::to_string(slot) + ".ra"; }
static std::string token_file() { return home + "/ra_token"; }

// Another thread writes and deletes them; no frame of the game goes by.
static bool file_is(const std::string &path, bool there)
{
    for (int i = 0; i < 1000 && fs::exists(path) != there; i++)
        SDL_Delay(5);
    return fs::exists(path) == there;
}

// A text that may be in several lines.
static bool reads(const std::string &text)
{
    std::string all = screen_texts(), want = text;
    std::erase_if(all, [](char c) { return c == ' ' || c == '|'; });
    std::erase(want, ' ');
    return all.find(want) != std::string::npos;
}

static void write_rom()
{
    std::string rom(0x1000, '\0');
    const uint32_t places[] = { 0x200, 0, 0, 0x100, 0x300, 0, 0, 0x100 };
    memcpy(rom.data() + 0x20, places, sizeof places);
    const uint32_t icon = 0x400;
    memcpy(rom.data() + 0x68, &icon, 4);
    std::ofstream(fake.rom, std::ios::binary) << rom;
}

// A new device with a game on it, before ra_start().
static void begin(bool enabled, bool token, int width = 640, int height = 480)
{
    ra_stop();
    test_start(width, height);
    fake_server::reset();
    fs::remove_all(home);
    fs::create_directories(home + "/shared_prefs");
    fs::create_directories(home + "/savestates");
    memset(ram, 0, 0x400000);
    sounds = 0;
    write_rom();
    ra::Settings settings;
    settings.enabled = enabled;
    ra::save_settings(app_prefs_folder(), settings);
    if (token)
        ra::save_login(home, { fake_server::USER, fake_server::TOKEN });
}

// The same with the game known to the server, and the pop-ups of the start gone.
static void begin_game(int width = 640, int height = 480)
{
    begin(true, true, width, height);
    ra_start(fake.rom.c_str());
    WAIT(ra_game_title() != nullptr);
    game_frames(3); // an achievement counts once its condition was false
}

static std::string unlocked_line(int points) { return trf(STR_achievements_achievement_unlocked, points); }

// `from` leaves out what is below a dialog.
static bool texts_overlap(size_t from = 0)
{
    for (size_t i = from; i < drawn.size(); i++)
        for (size_t j = from; j < i; j++) {
            const Drawn &a = drawn[i], &b = drawn[j];
            if (a.x + 1 < b.x + b.w && b.x + 1 < a.x + a.w && a.y + a.h * 0.3f < b.y + b.h && b.y + b.h * 0.3f < a.y + a.h) {
                std::cerr << "\"" << a.text << "\" is over \"" << b.text << "\"\n";
                return true;
            }
        }
    return false;
}

// --- the account ---

// The rows of RetroAchievements alone, as the settings have them.
class Rows : public Screen {
public:
    Rows() { build(); }
    void draw(float width, float height) override
    {
        rows_.draw(scaffold(width, height, "Rows", "", default_hints(), [this] { ui_pop(this); }));
    }
    void key(int code, bool down) override
    {
        if (down && rows_.key(code) == MenuCursor::CANCEL)
            ui_pop(this);
    }

private:
    RowList rows_;
    void build()
    {
        rows_.clear();
        ra_settings_rows(rows_, [this] {
            build();
            ui_redraw();
        });
    }
};

// The row that the cursor reaches after so many steps.
static void choose(int row)
{
    press_times(KEY_UP, 20);
    press_times(KEY_DOWN, row);
    press(KEY_A);
}

static void open_rows()
{
    ui_open();
    ui_push(std::make_unique<Rows>());
    frame();
}

static void type(const std::string &text)
{
    SDL_Event event = {};
    event.type = SDL_TEXTINPUT;
    snprintf(event.text.text, sizeof event.text.text, "%s", text.c_str());
    ui_event(&event);
    frame();
}

// With the pad alone, but for the letters.
static void enter_login(const std::string &user, const std::string &password)
{
    press_times(KEY_UP, 20);
    press(KEY_A);
    CHECK(on_screen(tr(STR_common_ok)));
    type(user);
    press(KEY_ENTER);
    CHECK(!on_screen(tr(STR_common_ok)));
    CHECK(screen_texts().find(user) != std::string::npos); // behind what was there
    press(KEY_DOWN);
    press(KEY_A);
    type(password);
    CHECK(!on_screen(password));
    press(KEY_ENTER);
    CHECK(!on_screen(password));
}

static void test_sign_in()
{
    begin(false, false);
    ra_start(fake.rom.c_str());
    open_rows();
    CHECK(on_screen(tr(STR_settings_retroachievements_username)));
    // it is not encrypted here, so nothing says so
    CHECK(screen_texts().find("ncrypted") == std::string::npos);
    CHECK(screen_texts().find("\xe5\x8a\xa0\xe5\xaf\x86") == std::string::npos);

    // nothing happens without both
    choose(2);
    CHECK_EQUAL(fake_server::asked("r=login2"), 0);

    enter_login(" Kim ", "wrong");
    press(KEY_DOWN);
    press(KEY_A);
    WAIT(on_screen("Invalid user/password combination. Please try again."));
    CHECK_EQUAL(fake_server::asked("p=wrong"), 1);
    CHECK_EQUAL(fake_server::asked("u=Kim&"), 1); // without the spaces
    CHECK(!fs::exists(token_file()));
    CHECK(!ra::state().signed_in);

    enter_login("", fake_server::PASSWORD); // the name is still there
    press(KEY_DOWN);
    fake_server::set_mode(fake_server::SILENT);
    press(KEY_A);
    WAIT(on_screen(tr(STR_ra_signing_in)));
    press(KEY_A); // a second one while the first is under way
    settle();
    CHECK_EQUAL(fake_server::asked(std::string("p=") + fake_server::PASSWORD), 1);
    fake_server::time_out();
    fake_server::set_mode(fake_server::ANSWERS);
    WAIT(!on_screen(tr(STR_ra_signing_in)));
    CHECK(!ra::state().signed_in);

    enter_login("", fake_server::PASSWORD);
    press(KEY_DOWN);
    press(KEY_A);
    WAIT(ra::state().signed_in && fs::exists(token_file()));
    ra_frame();
    press_times(KEY_UP, 20);
    CHECK(on_screen(tr(STR_settings_sign_out)));
    CHECK(on_screen("Kim"));
    CHECK(on_screen(trf(STR_settings_hardcore, "1,234,567")) && on_screen(trf(STR_settings_casual, "56")));
    struct stat info = {};
    CHECK_EQUAL(stat(token_file().c_str(), &info), 0);
    CHECK_EQUAL(info.st_mode & 0777, 0600);
    CHECK_EQUAL(read(token_file()), std::string("Kim\n") + fake_server::TOKEN + "\n");
    CHECK(!on_disk(fake_server::PASSWORD));
    CHECK(!on_disk("wrong"));

    // the game is known only after the switch, without a new start
    CHECK_EQUAL(fake_server::asked("r=achievementsets"), 0);
    choose(1); // the switch
    CHECK(on_screen(tr(STR_settings_enable_retroachievements)));
    CHECK(ra::load_settings(app_prefs_folder()).enabled);
    WAIT(ra_game_title() != nullptr);
    CHECK_EQUAL(ra_game_title(), "Smoke Test");
    int earned = 0, total = 0;
    CHECK(ra_counts(&earned, &total));
    CHECK_EQUAL(earned, 1);
    CHECK_EQUAL(total, 5);
    CHECK(ra_has_leaderboards());
    // and goes with it
    choose(1); // the switch
    WAIT(ra_game_title() == nullptr);
    CHECK(!ra_counts(&earned, &total));
    CHECK(fs::exists(token_file()));
    // back again: with the token, nobody has to sign in
    choose(1); // the switch
    WAIT(ra_game_title() != nullptr);
    CHECK_EQUAL(fake_server::asked(std::string("t=") + fake_server::TOKEN + "&") > 0, true);

    choose(0);
    WAIT(on_screen(tr(STR_settings_retroachievements_username)));
    CHECK(!fs::exists(token_file()));
    WAIT(ra_game_title() == nullptr);
    CHECK(!on_disk(fake_server::TOKEN));

    // what was typed does not outlive the settings
    enter_login("Somebody", "wrong");
    ui_close_all();
    WAIT(!ui_is_open());
    ra_frame();
    open_rows();
    CHECK(screen_texts().find("Somebody") == std::string::npos);
    CHECK(screen_texts().find("Kim") == std::string::npos);
    ui_close_all();
    frame();
    ra_stop();
}

// Signing out while the server is still thinking about the password.
static void test_sign_out_early()
{
    begin(true, true);
    fake_server::set_mode(fake_server::SILENT);
    ra_start(fake.rom.c_str());
    WAIT(fake_server::waiting() == 1);
    CHECK(ra::state().status == ra::State::RESUMING);
    ra::sign_out();
    WAIT(ra::state().status == ra::State::NONE);
    fake_server::set_mode(fake_server::ANSWERS);
    for (int i = 0; i < 20; i++) {
        ra_frame();
        SDL_Delay(5);
    }
    CHECK(!ra::state().signed_in);
    CHECK(!fs::exists(token_file()));
    ra_stop();
}

// The rows in every shape of display: nothing is cut or out of the window.
struct Size {
    int width, height;
};
static const Size sizes[] = { { 640, 480 }, { 480, 320 }, { 1280, 720 }, { 1920, 1152 }, { 720, 720 }, { 1080, 1240 }, { 480, 854 } };

static void test_rows_sizes()
{
    for (const Size &size : sizes) {
        begin(true, true, size.width, size.height);
        ra_start(fake.rom.c_str());
        open_rows();
        WAIT(on_screen(tr(STR_settings_sign_out)) && ra_game_title() != nullptr && ra_layer.visible());
        ra::layer_stop(); // the welcome would be over the rows
        frame();
        for (int i = 0; i < 10; i++) {
            CHECK(!texts_overlap());
            press(KEY_DOWN);
        }
        CHECK(on_screen(tr(STR_settings_show_rich_presence_on_screen)));
        press(KEY_A);
        CHECK(ra::load_settings(app_prefs_folder()).show_rich_presence);
        ra_stop();
    }
}

// --- the game ---

static void test_start_and_unlock()
{
    begin(true, true);
    CHECK_EQUAL(ra_layer.visible(), 0);
    ra_start(fake.rom.c_str());
    WAIT(on_screen(trf(STR_achievements_welcome, "Kim")));
    CHECK(on_screen(tr(STR_common_retroachievements)));
    CHECK(on_screen(trn(PLURAL_achievements_points_casual, 56, 56)));
    CHECK_EQUAL(ui_is_open(), 0);
    CHECK_EQUAL(calls_left(), 0u); // nothing was paused or opened for it
    CHECK(ra_layer.next_ms() > 0 && ra_layer.next_ms() <= 2600);
    WAIT(on_screen(tr(STR_achievements_now_playing)));
    CHECK(on_screen("Smoke Test"));
    CHECK(on_screen(trn(PLURAL_achievements_achievements_casual, 5, 1, 5)));
    CHECK_EQUAL(fake_server::asked("p="), 0);
    CHECK_EQUAL(fake_server::asked("r=startsession"), 1);
    CHECK_EQUAL(fake_server::asked("h=1"), 0); // never hardcore

    game_frames(3);
    CHECK_EQUAL(fake_server::asked("r=awardachievement"), 0);
    ram[0x10] = 1;
    WAIT(on_screen(unlocked_line(5)));
    CHECK(on_screen("First Key") && on_screen("Press a key"));
    WAIT(sounds == 1); // it is made after the message was given
    CHECK(!texts_overlap());
    WAIT(fake_server::unlocked(1));
    CHECK_EQUAL(fake_server::asked("r=awardachievement"), 1);
    CHECK_EQUAL(fake_server::asked("&a=1&h=0&"), 1);
    int earned = 0, total = 0;
    WAIT(ra_counts(&earned, &total) && earned == 2);
    // each only once
    ram[0x10] = 0;
    game_frames(3);
    ram[0x10] = 1;
    game_frames(3);
    CHECK_EQUAL(fake_server::asked("r=awardachievement"), 1);

    // the pictures of it are kept
    WAIT(fs::exists(home + "/cache/ra/Badge_1.png"));

    // everything goes again, and then a frame costs one comparison
    CHECK(wait_until([] { return !ra_layer.visible(); }, 12));
    frame();
    CHECK_EQUAL(drawn.size(), 0u);
    CHECK_EQUAL(ra_layer.next_ms(), -1);

    // nothing is looked at while the menu is open: the game stands still
    ui_open();
    frame();
    ram[0x12] = 1;
    game_frames(5);
    CHECK_EQUAL(fake_server::asked("&a=2&"), 0);
    ui_close_all();
    frame();
    ram[0x12] = 0;
    ra_stop();
    CHECK_EQUAL(ra_layer.visible(), 0);
}

static void test_indicators()
{
    begin_game();
    ram[0x11] = 1; // a challenge: only its picture
    CHECK(wait_until([] { return fake_server::asked("Badge/2.png") > 0; }));
    ram[0x14] = 1;
    WAIT(on_screen("Ten Frames"));
    CHECK(on_screen("1/10") || on_screen("2/10") || on_screen("3/10") || on_screen("4/10"));
    ram[0x14] = 0;
    ram[0x11] = 0;
    ra::Settings settings = ra::settings();
    settings.show_rich_presence = true;
    settings.notifications = settings.sound = false;
    ra::change_settings(settings);
    WAIT(on_screen("Looking at the test pattern"));
    // over the game only
    ui_open();
    ra_frame();
    frame();
    CHECK(!on_screen("Looking at the test pattern"));
    ui_close_all();
    frame();
    // no pop-up without the switch, but the unlock counts
    ram[0x10] = 1;
    WAIT(fake_server::unlocked(1));
    game_frames(2);
    frame();
    CHECK(!on_screen(unlocked_line(5)));
    CHECK_EQUAL(sounds, 0);
    settings.show_rich_presence = false;
    ra::change_settings(settings);
    WAIT(!on_screen("Looking at the test pattern"));
    ra_stop();
}

// All of the others, too: the last one brings "completed".
static void test_mastery()
{
    begin_game();
    ram[0x10] = ram[0x11] = ram[0x12] = ram[0x14] = ram[0x17] = 1;
    WAIT(on_screen(tr(STR_achievements_game_completed)));
    CHECK(on_screen("Smoke Test"));
    CHECK(on_screen(trn(PLURAL_achievements_all_achievements_earned_casual_2, 5, 5)));
    int earned = 0, total = 0;
    WAIT(ra_counts(&earned, &total) && earned == 5);
    ra_stop();
}

static void test_spectator_and_unofficial()
{
    begin(true, true);
    ra::Settings settings;
    settings.enabled = settings.spectator = settings.unofficial = true;
    ra::save_settings(app_prefs_folder(), settings);
    ra_start(fake.rom.c_str());
    WAIT(ra_game_title() != nullptr);
    game_frames(3);
    ram[0x10] = 1;
    WAIT(on_screen(unlocked_line(5)));
    ram[0x16] = 1;
    WAIT(on_screen("Not Official"));
    settle();
    CHECK_EQUAL(fake_server::asked("r=awardachievement"), 0); // spectators tell nobody
    ra_stop();
}

// --- states and a reset ---

// How many frames until achievement 3 has its ten.
static int frames_until_unlock()
{
    const int before = fake_server::asked("&a=3&");
    for (int i = 1; i <= 30; i++) {
        game_frames(1);
        if (fake_server::asked("&a=3&") > before)
            return i;
    }
    return -1;
}

static void load_state(int slot)
{
    ra_before_state_load();
    ra_after_state_load(slot);
    settle();
    std::promise<void> read; // by another thread, which a slow disk keeps longer
    ra::post_file_job([&] { read.set_value(); });
    read.get_future().wait();
    settle();
}

static void test_states()
{
    // 4 frames, a state, 4 more: with the state it is 4 again
    begin_game();
    ram[0x14] = 1;
    game_frames(4);
    ra_after_state_save(3);
    CHECK(file_is(progress_file(3), true));
    game_frames(4);
    load_state(3);
    // three frames are left out, then six are missing
    CHECK_EQUAL(frames_until_unlock(), 3 + 6);

    // the same without a load
    begin_game();
    ram[0x14] = 1;
    game_frames(4);
    CHECK_EQUAL(frames_until_unlock(), 6);

    // a state without a file, or with a broken one: from the start
    for (bool broken : { false, true }) {
        begin_game();
        if (broken)
            std::ofstream(progress_file(5)) << "this is no progress";
        ram[0x14] = 1;
        game_frames(8);
        load_state(5);
        CHECK_EQUAL(frames_until_unlock(), 3 + 10);
    }

    // a reset too, and memory that changes with it unlocks nothing
    begin_game();
    ram[0x14] = 1;
    game_frames(8);
    ra_after_reset();
    ram[0x10] = 1;
    game_frames(1);
    ram[0x10] = 0;
    CHECK_EQUAL(frames_until_unlock(), 2 + 10);
    CHECK_EQUAL(fake_server::asked("&a=1&"), 0);

    // a load that did not work: the count goes on after the pause
    begin_game();
    ram[0x14] = 1;
    game_frames(4);
    ra_before_state_load();
    CHECK_EQUAL(frames_until_unlock(), 3 + 6);

    // files that belong to no state any more
    std::ofstream(progress_file(1)) << "old";
    ra_state_deleted(1);
    CHECK(file_is(progress_file(1), false));
    ra_stop();
    std::ofstream(progress_file(2)) << "old";
    ra_after_state_save(2); // without RetroAchievements
    CHECK(!fs::exists(progress_file(2)));
}

// A state from the first moment: the game is not known yet.
static void test_early_state()
{
    begin_game();
    ram[0x14] = 1;
    game_frames(4);
    ra_after_state_save(3);
    CHECK(file_is(progress_file(3), true));
    const std::string saved = read(progress_file(3));
    CHECK(!saved.empty());

    begin(true, true);
    std::ofstream(progress_file(3), std::ios::binary) << saved;
    fake_server::set_mode(fake_server::SILENT);
    ra_start(fake.rom.c_str());
    WAIT(fake_server::waiting() == 1);
    load_state(3);
    fake_server::answer_late();
    WAIT(ra_game_title() != nullptr);
    game_frames(5);
    ram[0x14] = 1;
    CHECK_EQUAL(frames_until_unlock(), 6); // four are in the state
    ra_stop();
}

// --- the server ---

static void test_server_gone()
{
    begin_game();
    fake_server::set_mode(fake_server::GONE);
    ram[0x10] = 1;
    WAIT(on_screen(unlocked_line(5))); // it counts, and is said
    WAIT(fake_server::asked("&a=1&") >= 2);
    CHECK(!fake_server::unlocked(1));
    // more of them wait
    ram[0x17] = 1;
    WAIT(on_screen(unlocked_line(50)));
    int earned = 0, total = 0;
    CHECK(ra_counts(&earned, &total) && earned == 3);
    fake_server::set_mode(fake_server::ANSWERS);
    CHECK(wait_until([] { return fake_server::unlocked(1) && fake_server::unlocked(6); }, 20));
    ra_stop();

    // no server at the start: the game goes on, and nothing is said about it
    begin(true, true);
    fake_server::set_mode(fake_server::GONE);
    ra_start(fake.rom.c_str());
    WAIT(ra::state().status == ra::State::FAILED);
    CHECK(ra_game_title() == nullptr);
    CHECK_EQUAL(ra_layer.visible(), 0);
    CHECK(fs::exists(token_file())); // it is still good
    ra_after_state_save(1);
    ra_before_state_load();
    ra_after_state_load(1);
    ra_after_reset();
    game_frames(5);
    fake_server::set_mode(fake_server::ANSWERS);
    CHECK(wait_until([] { return ra_game_title() != nullptr; }, 25)); // by itself
    ra_stop();
}

// A full card: the player hears of it, and the switch counts all the same.
static void test_settings_not_written()
{
    begin(false, true);
    ra_start(fake.rom.c_str());
    open_rows();
    WAIT(ra::state().signed_in);
    ra_frame();
    frame();
    fs::remove_all(app_prefs_folder());
    std::ofstream(app_prefs_folder()) << "a file, not a folder";
    choose(1);
    CHECK(reads(trf(STR_state_could_not_save_to, app_prefs_folder())));
    WAIT(ra_game_title() != nullptr);
    ra_stop();
}

static void test_other_games()
{
    for (bool known : { false, true }) {
        begin(true, true);
        fake_server::set_game(known, false);
        ra_start(fake.rom.c_str());
        WAIT(ra::state().signed_in && fake_server::asked("r=achievementsets") == 1 && fake_server::waiting() == 0);
        for (int i = 0; i < 20; i++) {
            ra_frame();
            SDL_Delay(5);
        }
        int earned = 0, total = 0;
        CHECK(!ra_counts(&earned, &total));
        CHECK(!ra_has_leaderboards());
        CHECK(!ra::state().achievements && !ra::state().leaderboards); // nobody shows them
        ui_open();
        ui_push(make_achievements_screen());
        ra_frame();
        settle();
        WAIT(on_screen(known ? tr(STR_achievements_this_game_has_no_achievements)
                             : tr(STR_achievements_this_game_isn_t_identified_in_retroachievements)));
        ra_stop();
    }
    // the screens are open before the server has answered that it does not know it,
    // or that there is nobody to answer
    for (auto mode : { fake_server::ANSWERS, fake_server::GONE })
        for (bool boards : { false, true }) {
            begin(true, true);
            fake_server::set_game(false, false);
            fake_server::hold("r=achievementsets");
            ra_start(fake.rom.c_str());
            WAIT(ra::state().signed_in && fake_server::waiting() == 1);
            ui_open();
            ui_push(boards ? make_leaderboards_screen() : make_achievements_screen());
            ra_frame();
            settle();
            CHECK_EQUAL(fake_server::waiting(), 1);
            fake_server::hold("");
            fake_server::set_mode(mode);
            if (mode == fake_server::GONE)
                fake_server::time_out();
            else
                fake_server::answer_late();
            WAIT(on_screen(tr(STR_achievements_this_game_isn_t_identified_in_retroachievements)));
            settle();
            ra_frame();
            frame();
            CHECK(!on_screen(tr(STR_common_loading)));
            ra_stop();
        }
    // not a DS game at all
    begin(true, true);
    std::ofstream(fake.rom, std::ios::binary) << "PK";
    ra_start(fake.rom.c_str());
    WAIT(ra::state().signed_in);
    settle();
    CHECK(ra_game_title() == nullptr);
    CHECK_EQUAL(fake_server::asked("r=achievementsets"), 0);
    ra_stop();
}

// The end at any time, with a server that says nothing.
static void test_exit()
{
    for (const char *kind : { "r=login2", "r=achievementsets", "r=awardachievement", "" }) {
        const std::string what = kind;
        if (what == "r=awardachievement" || what.empty()) {
            begin_game();
            fake_server::set_mode(fake_server::SILENT);
            ram[0x10] = 1;
        } else {
            begin(true, true);
            fake_server::set_mode(what == "r=login2" ? fake_server::SILENT : fake_server::ANSWERS);
            ra_start(fake.rom.c_str());
            if (what == "r=achievementsets")
                WAIT(fake_server::asked("r=login2") == 1);
            fake_server::set_mode(fake_server::SILENT);
        }
        if (!what.empty())
            WAIT(fake_server::asked(what) >= 1);
        const auto began = Clock::now();
        ra_stop();
        const double took = seconds_since(began);
        std::cout << "the end after " << (what.empty() ? "nothing" : what) << " takes " << took << " s\n";
        CHECK(took < 1.0);
        CHECK_EQUAL(fake_server::waiting(), 0);
        CHECK(fake_server::cancels() > 0);
        // a second end, and calls after it, do nothing
        ra_stop();
        ra_frame();
        ra_after_reset();
        CHECK(ra_game_title() == nullptr);
        CHECK_EQUAL(ra_layer.visible(), 0);
    }
    // an unlock whose answer is on its way is waited for
    begin_game();
    ram[0x10] = 1;
    game_frames(1);
    ra_stop();
    CHECK(fake_server::unlocked(1));
}

// --- the lists ---

static void test_lists()
{
    for (const Size &size : sizes) {
        begin_game(size.width, size.height);
        ram[0x14] = 1;
        game_frames(4);
        ram[0x14] = 0;
        ram[0x10] = 1;
        WAIT(fake_server::unlocked(1));
        game_frames(2);
        ra::layer_stop(); // the pop-ups would be over the lists

        ui_open();
        ui_push(make_achievements_screen());
        WAIT(on_screen("First Key"));
        CHECK(on_screen(tr(STR_common_achievements)));
        CHECK(on_screen(trf(STR_achievement_count_ratio, 2, 5)));
        CHECK(on_screen(trf(STR_common_pts, 61)));
        bool progress = false, locked = false, unlocked = false, recent = false;
        for (int i = 0; i < 6; i++) {
            progress = progress || on_screen("4/10");
            locked = locked || on_screen(trf(STR_label_with_count, tr(STR_ra_locked), 3));
            unlocked = unlocked || on_screen(trf(STR_label_with_count, tr(STR_ra_unlocked), 1));
            recent = recent || on_screen(trf(STR_label_with_count, tr(STR_ra_recently_unlocked), 1));
            CHECK(!texts_overlap());
            press(KEY_DOWN);
        }
        CHECK(progress);
        CHECK(locked);
        CHECK(unlocked);
        CHECK(recent);
        // the details of each
        press_times(KEY_UP, 20);
        for (int i = 0; i < 5; i++) {
            const size_t below = drawn.size();
            press(KEY_A);
            CHECK(on_screen(tr(STR_common_close)));
            CHECK(!texts_overlap(below));
            press(KEY_B);
            CHECK(on_screen(tr(STR_common_achievements)));
            CHECK(!on_screen(tr(STR_common_close)));
            press(KEY_DOWN);
        }
        press(KEY_Y); // again
        WAIT(on_screen(trf(STR_common_pts, 61)));
        press(KEY_B);
        CHECK_EQUAL(ui_is_open(), 1); // the menu

        ui_push(make_leaderboards_screen());
        WAIT(on_screen("Highest Number"));
        CHECK(!texts_overlap());
        press(KEY_DOWN);
        CHECK(!texts_overlap());
        press(KEY_UP);
        press(KEY_A);
        WAIT(on_screen("Player1"));
        CHECK(on_screen(trf(STR_leaderboard_rank, 1)));
        CHECK(on_screen("99,990"));
        CHECK(!texts_overlap());
        press_times(KEY_DOWN, 30);
        CHECK(on_screen("Player25"));
        press(KEY_R1);
        WAIT(on_screen("Player101"));
        press_times(KEY_DOWN, 12);
        CHECK(on_screen("Kim"));
        CHECK(!texts_overlap());
        press(KEY_LEFT);
        WAIT(on_screen("Player1"));
        tap_text(tr(STR_leaderboards_around_me));
        WAIT(on_screen("Player101"));
        press(KEY_B);
        WAIT(on_screen("Highest Number"));
        press(KEY_DOWN);
        press(KEY_A);
        WAIT(on_screen("LeaderboardData not found in response"));
        press(KEY_B);
        press(KEY_B);
        settle();
        CHECK(!ra::state().achievements && !ra::state().leaderboards && !ra::state().entries); // nothing is kept

        ui_close_all();
        frame();
        CHECK(!ui_is_open());
        ra_stop();
    }

    // without an account
    begin(true, false);
    ra_start(fake.rom.c_str());
    ui_open();
    ui_push(make_achievements_screen());
    frame();
    CHECK(reads(tr(STR_achievements_sign_in_at_settings_retroachievements_to_see)));
    ui_push(make_leaderboards_screen());
    frame();
    CHECK(reads(tr(STR_leaderboards_sign_in_at_settings_retroachievements_to_see)));
    CHECK_EQUAL(fake_server::asked(""), 0); // nobody is asked for anything
    ra_stop();
}

int main(int, char **arguments)
{
    home = arguments[1];
    static constexpr struct { const char *name; void (*run)(); } tests[] = {
        { "sign in", test_sign_in }, { "sign out early", test_sign_out_early }, { "rows", test_rows_sizes },
        { "start and unlock", test_start_and_unlock }, { "indicators", test_indicators }, { "mastery", test_mastery },
        { "spectator", test_spectator_and_unofficial }, { "states", test_states }, { "early state", test_early_state },
        { "server gone", test_server_gone }, { "other games", test_other_games }, { "exit", test_exit },
        { "lists", test_lists }, { "settings not written", test_settings_not_written },
    };
    for (const auto &test : tests) {
        const int before = check_failures;
        std::cerr << "== " << test.name << "\n";
        const auto began = Clock::now();
        test.run();
        std::cerr << "   " << seconds_since(began) << " s\n";
        if (check_failures != before)
            std::cerr << "the last screen: " << screen_texts() << "\n";
    }
    test_stop();
    SDL_Quit();
    return check_result("ra-session");
}
