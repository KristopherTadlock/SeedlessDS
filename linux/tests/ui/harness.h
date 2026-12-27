// The screens without a display and without the game: a test presses keys and
// touches, and looks at the texts that were drawn. The whole of ui/ is real;
// the app behind it is `fake`, which notes what it is asked for.
//
// Link seedless_ui, seedless_parts and seedless_fake_app. The fake has a weak
// version of everything in parts.h, play.h and ra.h, so a part that is linked
// too replaces its own.
#pragma once

#include <string>
#include <vector>

#include "app_api.h"
#include "check.h"
#include "internal.h"
#include "layer.h"
#include "parts.h"
#include "play.h"
#include "ra.h"
#include "ui.h"

struct Fake {
    settings_t settings, global;
    bool per_game = false, playing = true, touch = false, lid = false;
    int width = 640, height = 480, turn = 0;
    std::string rom;                    // a small file, made by test_start()
    std::string game = "Smoke (Test)";
    bool icon = true;                   // the ROM has one
    // RetroAchievements
    const char *title = nullptr;
    bool leaderboards = false;
    int earned = 0, total = 0;
    bool pop_up = false;                // its layer is visible
    // touch controls
    bool controls = true;
    bool controls_layer = false;
    bool pen = false;                   // the touch pointer is on
    bool pen_layer = false;             // it is seen
    int save_result = 0;                // of the settings

    std::vector<std::string> calls;     // "reset", "lid 1", "shortcut 4 0", "save 0" and so on
};
extern Fake fake;

struct Drawn {
    std::string text;
    float x, y, w, h;
    bool cut;           // too long: it ends with an ellipsis
};
extern std::vector<Drawn> drawn;    // by the last frame, what is visible of it

// A fresh fake, closed screens, and a window of this size.
void test_start(int width = 640, int height = 480);
void test_stop();

// Draws once, and checks that no text is left or right of the window.
void frame();
void press(int code);           // down and up, and a frame
void press_times(int code, int times);
void run_for(int ms);           // what the main loop does while a screen is open

// The whole text. Of several the last one drawn is taken: that of a dialog.
const Drawn *find_text(const std::string &text);
bool on_screen(const std::string &text);
std::string screen_texts();     // for a message
void finger(Uint32 type, float x, float y, SDL_FingerID id = 1);
void tap(float x, float y);
void tap_text(const std::string &text);

bool called(const std::string &call);   // and forgets it
// The number of calls that were not asked for with called().
size_t calls_left();

// thimsy-plane's keyboard; only the menu's test has it (fake_plane.cpp).
struct FakePlane {
    bool ready = false, refuses = false;
    int state = -1;             // what poll() gives
    int type = -1, closed = 0;
    std::string start, text;
};
extern FakePlane fake_plane;
