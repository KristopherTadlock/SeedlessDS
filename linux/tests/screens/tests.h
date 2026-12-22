// What the tests of the screens share.
#pragma once

#include <cstdint>
#include <set>
#include <string>
#include <vector>

#include "harness.h"

// The core's part of the cheats and the states.
struct FakeCheat {
    std::string name, note;
    int folder = -1;
    bool enabled = false;
};
struct FakeFolder {
    std::string name;
    bool only_one = false;
};
struct FakeCustom {
    std::string name;
    std::vector<int32_t> codes;
    bool enabled = false;
};
struct FakeCore {
    std::vector<FakeCheat> cheats;
    std::vector<FakeFolder> folders;
    std::vector<FakeCustom> customs;
    int names = 0;              // how often a name was asked for
    int updates = 0;
    int add_result = 0;
    std::vector<std::string> pictures;  // the states that were looked into
    int picture_result = 0;
    bool saving = false;        // a state is being written
};
extern FakeCore core;

extern std::string place;       // a folder for the files of this run
extern std::string prefs_place; // the one for the settings, when it is another
extern std::string licenses;    // the app's
std::string file_text(const std::string &path);
void make_file(const std::string &path, const std::string &text);

// Opens a screen as the only one, and draws it.
void show(ScreenPtr screen);
// Whether the texts together have this, however its lines are broken.
bool has(const std::string &text);
// Goes to where a text is visible, and touches it.
void find_row(const std::string &text);
void tap_row(const std::string &text);
// All texts of a screen, from the top to the bottom.
std::set<std::string> all_texts();
void enter_text(const std::string &text);

void test_settings();
void test_screens();
void test_cheats();
