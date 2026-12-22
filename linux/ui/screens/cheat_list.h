// What the list of cheats shows, without a screen. The names stay in the core
// until a row is drawn: a game can have thousands of cheats.
#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "seedless.h"

struct CheatRow {
    enum Kind { FOLDER, OTHERS, DATABASE, CUSTOM, ADD } kind;
    int index;      // the core's number of the folder or the cheat

    bool is_header() const { return kind == FOLDER || kind == OTHERS; }
};

// The database's cheats of this game by their folders, those without one last.
std::vector<CheatRow> cheat_database_rows(nds_t *core);
// The user's own ones, and a row to add another.
std::vector<CheatRow> cheat_custom_rows(nds_t *core);
int cheats_active(nds_t *core);
// Switches a cheat of the database. In a folder for only one the others go off.
void cheat_switch(nds_t *core, int index, bool on);

// The core's text as UTF-8 without what is not UTF-8, trimmed as Java does.
std::string cheat_text(const char *text);
// For ASCII and the Latin letters of the app's languages.
std::string upper_case(const std::string &text);
// Pairs of up to eight hexadecimal digits, as CheatsScreen reads them.
std::optional<std::vector<int32_t>> parse_cheat(const std::string &text);
std::vector<std::string> cheat_lines(const int32_t *codes, uint32_t words);
// The text as lines of two numbers each; what is no number stays as it is.
std::vector<std::string> split_cheat(const std::string &text);

// cheats_core.c: for after nds_cheat_add_custom() and nds_cheat_remove_custom().
extern "C" void cheats_repair_custom(nds_t *core);
