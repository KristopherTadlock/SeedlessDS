// ControlLayout: where the touch controls and the two screens are, in
// ctrl_layout.xml. It is one file for all profiles and games. The screens have
// places of their own in each layout: see layout_places().
#pragma once

#include <array>
#include <set>

#include "prefs_file.h"

constexpr int CONTROL_GROUPS = 7;
extern const char *const control_ids[CONTROL_GROUPS]; // dpad, face, lbtn, rbtn, startselect, menu, extra

struct ControlLayout {
    struct Place {
        float x = 0, y = 0; // in dp, from the control's own place
        float scale = 1;
    };
    std::array<Place, CONTROL_GROUPS> controls;
    nudge_t top = { 1, 0, 0 };
    nudge_t bottom = { 1, 0, 0 };
    float external_scale = 1;
    std::set<std::string> hidden;   // names of controls, also those that only the app knows
    std::string background;         // a content address of Android

    void load(const std::string &folder, int layout);
    // The background stays as it is in the file.
    bool save(const std::string &folder, int layout) const;
    // Empties the file, which takes the background and the other layouts' places
    // away too.
    bool reset(const std::string &folder);
};
