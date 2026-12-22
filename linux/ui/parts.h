// The screens of the other parts, which the game menu and the settings open.
// Each part has stubs of its own (stubs.cpp in its folder) until it is written.
#pragma once

#include "screen.h"

class RowList;

// --- ui/screens ---
ScreenPtr make_settings_screen(bool per_game);
ScreenPtr make_state_screen(bool load);
ScreenPtr make_cheats_screen();
ScreenPtr make_help_screen();

// --- play ---
ScreenPtr make_presets_screen();
ScreenPtr make_edit_controls_screen();

// --- ra ---
ScreenPtr make_achievements_screen();
ScreenPtr make_leaderboards_screen();
// The RetroAchievements rows of the settings. `changed` makes the settings
// screen build its rows again.
void ra_settings_rows(RowList &rows, std::function<void()> changed);

// Only a title and a way back: for the stubs.
ScreenPtr make_empty_screen(string_id_t title);
