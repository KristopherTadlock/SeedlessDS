#include "fake_http.h"

#include <mutex>
#include <set>
#include <vector>

#include "make_png.h"
#include "ra.h"

namespace fake_server {

const char *const USER = "Kim", *const PASSWORD = "not-a-real-password", *const TOKEN = "TOKEN0123456789ab";

namespace {
struct Request {
    std::string url, post;
    ra_done_fn done;
    void *user;
    bool answered = false;
};
struct Answer {
    ra_done_fn done;
    void *user;
    int status;
    std::string body;
};
}
static std::mutex lock;
static std::vector<Request> requests;
static std::vector<Answer> answers;
static std::set<int> known;
static Mode mode;
static bool has_game, has_achievements;
static int cancel_count;
static std::string held;

static std::string value(const std::string &post, const std::string &name)
{
    const std::string all = "&" + post + "&", key = "&" + name + "=";
    const size_t at = all.find(key);
    if (at == std::string::npos)
        return "";
    const size_t from = at + key.size();
    return all.substr(from, all.find('&', from) - from);
}

static std::string achievement(int id, const char *title, const char *text, int points, int flags, const char *condition)
{
    const std::string number = std::to_string(id), badge = "https://media.example.invalid/Badge/" + number;
    return "{\"ID\":" + number + ",\"Title\":\"" + title + "\",\"Description\":\"" + text + "\",\"Flags\":"
        + std::to_string(flags) + ",\"Points\":" + std::to_string(points) + ",\"MemAddr\":\"" + condition
        + "\",\"Author\":\"Kim\",\"BadgeName\":\"" + number + "\",\"Created\":1700000000,\"Modified\":1700000000,"
          "\"Type\":null,\"Rarity\":50.0,\"RarityHardcore\":25.0,\"BadgeURL\":\"" + badge + ".png\",\"BadgeLockedURL\":\""
        + badge + "_lock.png\"}";
}

static std::string leaderboard(int id, const char *title, const char *text)
{
    return "{\"ID\":" + std::to_string(id) + ",\"Title\":\"" + title + "\",\"Description\":\"" + text
        + "\",\"Mem\":\"STA:0xH0020=1::CAN:0xH0020=2::SUB:0xH0020=3::VAL:0xH0021\",\"Format\":\"VALUE\","
          "\"LowerIsBetter\":false,\"Hidden\":false}";
}

static std::string sets()
{
    const std::string icon = "https://media.example.invalid/Images/1.png";
    std::string all, boards;
    if (has_achievements) {
        all = achievement(1, "First Key", "Press a key", 5, 3, "0xH0010=1") + ","
            + achievement(2, "Careful Step", "Do not fall", 10, 3, "0xH0011=1_T:0xH0012=1") + ","
            + achievement(3, "Ten Frames", "Stand on it", 25, 3, "M:0xH0014=1.10.") + ","
            + achievement(4, "Already There", "From last week", 1, 3, "0xH0015=1") + ","
            + achievement(5, "Not Official", "Still in the works", 3, 5, "0xH0016=1") + ","
            + achievement(6, "The One with a Name That Does Not End Where Anybody Would Expect a Name to End, Not Even Here",
                          "And a text that goes on: first to the left, then to the right, over the bridge, under the other "
                          "bridge, \\u7a7f\\u8fc7\\u68ee\\u6797\\uff0c\\u8d8a\\u8fc7\\u9ad8\\u5c71, past the third house with a red "
                          "door and so on until nobody can read all of it on a small display any more, whatever its shape",
                          50, 3, "0xH0017=1");
        boards = leaderboard(21, "Highest Number", "Of all numbers") + ","
            + leaderboard(22, "A Leaderboard with a Name That Is Longer Than the Display Is Wide, and Then Some More", "");
    }
    return "{\"Success\":true,\"GameId\":4711,\"Title\":\"Smoke Test\",\"ConsoleId\":18,\"ImageIconUrl\":\"" + icon
        + "\",\"RichPresenceGameId\":4711,\"RichPresencePatch\":\"Display:\\r\\nLooking at the test pattern\\r\\n\",\"Sets\":["
          "{\"AchievementSetId\":1,\"GameId\":4711,\"Title\":\"\",\"Type\":\"core\",\"ImageIconUrl\":\"" + icon
        + "\",\"Achievements\":[" + all + "],\"Leaderboards\":[" + boards + "]}]}";
}

static std::string entries(const std::string &post)
{
    std::string all;
    const bool around = !value(post, "u").empty();
    const int first = around ? 101 : 1;
    for (int i = 0; i < 25; i++) {
        const std::string number = std::to_string(first + i), user = around && i == 12 ? USER : "Player" + number;
        all += (i ? "," : "") + ("{\"User\":\"" + user) + "\",\"Rank\":" + number + ",\"Index\":" + number + ",\"Score\":"
            + std::to_string(100000 - (first + i) * 10) + ",\"DateSubmitted\":1700000000,\"AvatarUrl\":"
              "\"https://media.example.invalid/UserPic/" + user + ".png\"}";
    }
    return "{\"Success\":true,\"LeaderboardData\":{\"LBID\":21,\"LBFormat\":\"VALUE\",\"LowerIsBetter\":0,"
           "\"LBTitle\":\"Highest Number\",\"LBDesc\":\"\",\"LBMem\":\"\",\"GameID\":4711,\"LBAuthor\":\"Kim\","
           "\"LBCreated\":\"2026-01-01 00:00:00\",\"LBUpdated\":\"2026-01-01 00:00:00\",\"TotalEntries\":300,"
           "\"Entries\":[" + all + "]}}";
}

static Answer answer(const Request &request)
{
    Answer out = { request.done, request.user, 200, "" };
    const std::string kind = value(request.post, "r");
    if (request.post.empty()) {
        out.body = png(2, 1, 8, 2, std::string("\0\x40\x80\xc0\xff\x80\x40", 7));
        return out;
    }
    if (kind == "login2") {
        if (value(request.post, "u") != USER
            || (value(request.post, "p") != PASSWORD && value(request.post, "t") != TOKEN)) {
            out.status = 401;
            out.body = "{\"Success\":false,\"Code\":\"invalid_credentials\","
                       "\"Error\":\"Invalid user/password combination. Please try again.\"}";
            return out;
        }
        out.body = std::string("{\"Success\":true,\"User\":\"") + USER + "\",\"AccountType\":\"Registered\",\"Token\":\""
            + TOKEN + "\",\"Score\":1234567,\"SoftcoreScore\":56,\"Messages\":0,"
              "\"AvatarUrl\":\"https://media.example.invalid/UserPic/Kim.png\"}";
        return out;
    }
    if (kind == "lbinfo") { // anybody may ask
        if (value(request.post, "i") == "22") {
            out.status = 403;
            out.body = "{\"Success\":false,\"Error\":\"This one is closed.\"}";
        } else {
            out.body = entries(request.post);
        }
    } else if (value(request.post, "t") != TOKEN) {
        out.status = 401;
        out.body = "{\"Success\":false,\"Error\":\"Not signed in.\"}";
    } else if (kind == "achievementsets") {
        out.status = has_game ? 200 : 404;
        out.body = has_game ? sets() : "{\"Success\":false,\"Code\":\"not_found\",\"Error\":\"Unknown game.\"}";
    } else if (kind == "startsession") {
        std::string all;
        for (int id : known)
            all += (all.empty() ? "" : ",") + ("{\"ID\":" + std::to_string(id)) + ",\"When\":1700000000}";
        out.body = "{\"Success\":true,\"ServerNow\":1766000000,\"HardcoreUnlocks\":[],\"Unlocks\":[" + all + "]}";
    } else if (kind == "awardachievement") {
        const int id = atoi(value(request.post, "a").c_str());
        known.insert(id);
        out.body = "{\"Success\":true,\"Score\":1234567,\"SoftcoreScore\":61,\"AchievementID\":" + std::to_string(id)
            + ",\"AchievementsRemaining\":" + std::to_string(5 - known.size() + known.count(5)) + "}";
    } else {
        out.body = "{\"Success\":true}";
    }
    return out;
}

// --- ra_http_t ---

static void request(const ra_request_t *wanted, ra_done_fn done, void *user)
{
    std::lock_guard guard(lock);
    requests.push_back({ wanted->url, wanted->post != nullptr ? wanted->post : "", done, user });
    Request &item = requests.back();
    if (mode == SILENT || (!held.empty() && item.post.find(held) != std::string::npos))
        return;
    item.answered = true;
    answers.push_back(mode == GONE ? Answer{ done, user, 0, "" } : answer(item));
}

static void give_up()
{
    for (Request &item : requests)
        if (!item.answered) {
            item.answered = true;
            answers.push_back({ item.done, item.user, 0, "" });
        }
}

static void cancel_all()
{
    std::lock_guard guard(lock);
    cancel_count++;
    give_up();
}

static void done()
{
    std::vector<Answer> now;
    {
        std::lock_guard guard(lock);
        now.swap(answers);
    }
    for (const Answer &item : now) {
        const ra_answer_t out = { item.status, item.body.empty() ? nullptr : item.body.c_str(), item.body.size() };
        item.done(&out, item.user);
    }
}

static const ra_http_t functions = { request, cancel_all, done };

// --- for the test ---

void reset()
{
    std::lock_guard guard(lock);
    requests.clear();
    answers.clear();
    known = { 4 };
    mode = ANSWERS;
    has_game = has_achievements = true;
    cancel_count = 0;
    held.clear();
    ra_http = &functions;
}

void set_mode(Mode next)
{
    std::lock_guard guard(lock);
    mode = next;
}

void hold(const std::string &text)
{
    std::lock_guard guard(lock);
    held = text;
}

void set_game(bool is_known, bool achievements)
{
    std::lock_guard guard(lock);
    has_game = is_known;
    has_achievements = achievements;
}

void time_out()
{
    std::lock_guard guard(lock);
    give_up();
}

void answer_late()
{
    std::lock_guard guard(lock);
    mode = ANSWERS;
    for (Request &item : requests)
        if (!item.answered) {
            item.answered = true;
            answers.push_back(answer(item));
        }
}

int asked(const std::string &text)
{
    std::lock_guard guard(lock);
    int count = 0;
    for (const Request &item : requests)
        count += item.url.find(text) != std::string::npos || item.post.find(text) != std::string::npos;
    return count;
}

int waiting()
{
    std::lock_guard guard(lock);
    int count = 0;
    for (const Request &item : requests)
        count += !item.answered;
    return count;
}

bool unlocked(int achievement)
{
    std::lock_guard guard(lock);
    return known.count(achievement) != 0;
}

int cancels()
{
    std::lock_guard guard(lock);
    return cancel_count;
}

}
