// DualScreenPresets of the app.
#pragma once

#include "seedless.h"

constexpr int PRESETS = 3; // off, the top screen here, the bottom screen here

// Sets a preset with the other settings that it owns.
void preset_apply(settings_t &settings, int preset);
