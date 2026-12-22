// The touch controls of the app's EmulatorScreen.kt (ControlsOverlay): where
// they are, what a finger on them presses, and how they look. The layer over
// the game and the editor use the same.
#pragma once

#include <array>
#include <vector>

#include "layer.h"
#include "model/control_layout.h"

// the places in control_ids
enum ControlGroup { DPAD, FACE, LEFT, RIGHT, START_SELECT, MENU_BUTTON, EXTRA };

// bits of nds_input_t
enum DsKey { DS_UP, DS_DOWN, DS_LEFT, DS_RIGHT, DS_A, DS_B, DS_X, DS_Y, DS_L, DS_R, DS_START, DS_SELECT };

struct Area {
    float x = 0, y = 0, w = 0, h = 0;
    bool has(float px, float py) const { return px >= x && px < x + w && py >= y && py < y + h; }
};

// One place that takes a finger. The four caps of the D-pad are one button.
struct Button {
    enum Kind { DIRECTIONS, KEY, FUNCTION, MENU } kind;
    ControlGroup group;
    int number; // a DsKey, or SPECIAL_... of seedless.h
    Area area;
    float scale;
};

struct Controls {
    struct Group {
        bool there = false;
        Area area;      // with the room around the buttons, which the editor outlines
    };
    std::array<Group, CONTROL_GROUPS> groups;
    std::vector<Button> buttons; // from the lowest to the upper one
    float dp = 1;

    // `main` is false while a pad hides all but the menu button and the extra
    // buttons. The editor shows also what is hidden.
    void place(const settings_t &settings, const ControlLayout &layout, float width, float height, bool main,
               bool editing);
    // The button at this point or right beside it, or -1.
    int at(float x, float y) const;
};

// Pixels for one dp, as dp() has it while something is drawn.
float controls_dp(float width, float height);

// The directions of a finger on the D-pad, as bits of DsKey. It may have left
// the pad since it went down.
uint32_t controls_directions(const Area &pad, float x, float y, bool no_diagonals);

// `keys` and `functions` are held, as bits. For the editor `layout` tells what
// is hidden.
void controls_draw(const Controls &controls, const settings_t &settings, uint32_t keys, uint32_t functions,
                   const ControlLayout *editing);
