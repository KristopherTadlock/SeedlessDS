// RetroAchievements while the program runs: RetroAchievements.kt of the app.
//
// rcheevos' client (ra_core.h) belongs to one thread, as in the app. It hashes
// the game, reads what the server says and looks at the game's memory after
// each frame, so the main thread, which draws, only counts frames for it. What
// comes out of it is a State, which anyone may copy, and Notices for the
// pop-ups, which the main thread takes in ra_frame().
//
// All functions here are for the main thread if nothing else is said.
#pragma once

#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "account.h"

namespace ra {

struct Achievement {
    int id = 0;
    std::string title, description;
    int points = 0, state = 0;
    std::string progress;
    int percent = 0;
    std::string picture;
    bool unlocked() const { return state == 2; }
};
struct Bucket {
    int type = 0;
    std::string label;      // rcheevos' own, in English
    std::vector<Achievement> achievements;
};
struct Leaderboard {
    int id = 0;
    std::string title, description;
    int state = 0;
    std::string tracker;
};
struct LeaderboardBucket {
    int type = 0;
    std::string label;
    std::vector<Leaderboard> leaderboards;
};
struct Entry {
    int rank = 0;
    std::string user, value;
    bool you = false;
    std::string picture;
};

struct State {
    // the account
    bool signed_in = false;
    enum Status { NONE, SIGNING_IN, RESUMING, FAILED } status = NONE;
    std::string problem;    // the server's words for FAILED; may be empty
    std::string user, avatar;
    int score = 0, hardcore_score = 0;
    // the game; without a title it is not known
    std::string title, picture;
    int total = 0, unlocked = 0;
    bool has_leaderboards = false;
    // only while a List is there
    std::shared_ptr<const std::vector<Bucket>> achievements;
    std::shared_ptr<const std::vector<LeaderboardBucket>> leaderboards;
    std::shared_ptr<const std::vector<Entry>> entries;
    bool entries_failed = false;
    std::string entries_problem;
};

struct Notice {
    enum Kind {
        WELCOME, UNLOCK, SCOREBOARD, MASTERY,
        CHALLENGE, CHALLENGE_OVER, PROGRESS, PROGRESS_OVER, TRACKER, TRACKER_OVER, FAILED_ATTEMPT, PRESENCE,
        RUNTIME_OVER,   // challenges, trackers and progress
        GAME_OVER,      // all of it
        SIGNED_IN,      // title: the user, text: the token, id: for sign_out()
    } kind;
    int id = 0, points = 0, rank = 0, total = 0;
    bool subset = false;
    std::string title{}, text{}, picture{};
};

const Settings &settings();
// Writes them and does what they say, also in a running game.
// Returns false when they count for now, but could not be written.
bool change_settings(const Settings &settings);

State state();
unsigned version();             // another number for each change of the state
unsigned account_version();     // of its first part

void sign_in(const std::string &user, std::string password);
void sign_out();
// Signs in with the token of the last time, if there is one: the settings show
// the account also while RetroAchievements is off.
void resume();

// The lists of the server's game are kept only while a screen shows them.
class Lists {
public:
    Lists();
    ~Lists();
    Lists(const Lists &) = delete;
    Lists &operator=(const Lists &) = delete;
};
void refresh_achievements();
void refresh_leaderboards();
void fetch_entries(int leaderboard, bool around_user);

// For pictures.cpp. The functions run in the client's thread, the one of get()
// too; post() returns false while there is no such thread.
bool post(std::function<void()> job);
void get(const std::string &url, std::function<void(int status, std::string body)> done);
// In the thread that writes files, from any other.
void post_file_job(std::function<void()> job);

}
