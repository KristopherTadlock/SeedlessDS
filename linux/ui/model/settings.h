// DsSettings and SettingsRepo: what of the settings goes into which file. The
// settings themselves are settings_t, and config_save() and
// config_clear_per_game() of ../../src/seedless.h are here too.
#pragma once

#include "prefs_file.h"

// all settings
void settings_write(PrefsFile &file, const settings_t &settings);
// the settings that differ from `base`; the others are taken out
void settings_write_changes(PrefsFile &file, const settings_t &settings, const settings_t &base);
bool settings_equal(const settings_t &first, const settings_t &second);

// DsSettings.withFrameskip() and withDynamicRes(): the two exclude each other.
void settings_set_frameskip(settings_t &settings, int type);
void settings_set_dynamic_resolution(settings_t &settings, bool on);

constexpr int PRESETS = 3; // off, the top screen here, the bottom screen here
// DualScreenPresets.apply(): a preset with the other settings that it owns.
void settings_set_preset(settings_t &settings, int preset);
