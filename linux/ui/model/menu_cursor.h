// MenuCursor and MenuKeyRouter: one selected item in rows of `columns`, moved
// with the D-pad, the left stick or the keys of a keyboard.
#pragma once

// The key codes of Android that a menu knows. A screen gets every key as one
// of these, from pads (by position) and keyboards alike. The four letters are
// those that the menus print and stand where Nintendo has them, as the DS did:
// the right button accepts, the lower one goes back. Android's names for the
// codes have them the other way round, and in a game the key map decides.
enum MenuKey : int {
    KEY_BACK = 4, KEY_UP = 19, KEY_DOWN = 20, KEY_LEFT = 21, KEY_RIGHT = 22, KEY_CENTER = 23,
    KEY_ENTER = 66, KEY_PAGE_UP = 92, KEY_PAGE_DOWN = 93,
    KEY_A = 97,     // the right button of the four
    KEY_B = 96,     // the lower one
    KEY_X = 100,    // the upper one
    KEY_Y = 99,     // the left one
    KEY_L1 = 102, KEY_R1 = 103, KEY_START = 108, KEY_SELECT = 109, KEY_GUIDE = 110, KEY_ESCAPE = 111,
    KEY_NUMPAD_ENTER = 160,
};

bool key_is_accept(int code);
bool key_is_cancel(int code);
// -1 for the tab before, 1 for the one behind, 0 for another key
int key_is_tab(int code);

class MenuCursor {
public:
    enum Result { NONE, MOVED, ACCEPT, CANCEL, TAB_BACK, TAB_ON };

    int index = 0;

    // A count of 0 leaves nothing selected; a smaller one keeps the cursor on
    // the last item.
    void set_items(int count, int columns = 1);
    int count() const { return count_; }
    int columns() const { return columns_; }
    // MOVED only when the cursor is somewhere else than before.
    Result key(int code);

private:
    int count_ = 0, columns_ = 1;
};

// Turns the stick into presses of the D-pad: one for each time it leaves the
// middle, for the axis that is further out.
class StickKeys {
public:
    // -1 to 1. Returns KEY_LEFT and so on, or 0.
    int move(float x, float y);
    void reset() { held_ = 0; }
    // The direction that is held, for repeating it.
    int held() const { return held_; }

private:
    int held_ = 0;
};
