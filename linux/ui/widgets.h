// What the screens draw with. Sizes are in dp as in the app: dp() turns them
// into pixels. draw() of a screen is the only place to call these from, apart
// from RowList::key().
#pragma once

#include <functional>
#include <string>
#include <vector>

#include "imgui.h"
#include "screen.h"

// --- sizes and colours ---

float dp(float size);

namespace color {
constexpr ImU32 argb(uint32_t c) { return IM_COL32(c >> 16 & 255, c >> 8 & 255, c & 255, c >> 24); }
constexpr ImU32 BG = argb(0xff141317), SURFACE = argb(0xff1e1d24), SURFACE2 = argb(0xff2a2833);
constexpr ImU32 SURFACE3 = argb(0xff343240), LINE = argb(0x14ffffff), TEXT = argb(0xfff6f5f3);
constexpr ImU32 TEXT2 = argb(0xffb3b1bd), TEXT3 = argb(0xff7a7885), RED = argb(0xfff44336);
constexpr ImU32 RED_GLOW = argb(0x59f44336), GREEN = argb(0xff6fbf4a), GREEN_DIM = argb(0x2e6fbf4a);
constexpr ImU32 SWITCH_OFF = argb(0x29ffffff), GOLD = argb(0xffd4a017), EXTERNAL_EDIT = argb(0xffffc107);
constexpr ImU32 SCRIM = argb(0xdb000000), OVER_GAME = argb(0xf008070a), WHITE = argb(0xffffffff);
}

// --- drawing ---

ImDrawList *ui_list();

void fill(float x, float y, float w, float h, ImU32 color, float radius_dp = 0);
void outline(float x, float y, float w, float h, ImU32 color, float line_dp, float radius_dp = 0);

// Manrope 500, Manrope 700 and Space Grotesk 600; the sizes are the app's sp.
enum class Face { TEXT, BOLD, TITLE };
float line_height(float size, Face face = Face::TEXT);
float text_width(const std::string &text, float size, Face face = Face::TEXT);
// One line from its top left; returns its width. Text wider than `room` gets a
// little smaller, down to `shrink` of its size, and then an ellipsis.
float draw_text(float x, float y, const std::string &text, float size, ImU32 color, Face face = Face::TEXT,
                float room = 0, float shrink = 1);
// In the middle of a box, or at its left or right side.
void draw_text_in(float x, float y, float w, float h, const std::string &text, float size, ImU32 color,
                  Face face = Face::TEXT, float align = 0.5f, float shrink = 0.8f);
// With line breaks; returns the height. `color` 0 only measures, and `align`
// 0.5 puts each line in the middle.
float draw_paragraph(float x, float y, float room, const std::string &text, float size, ImU32 color,
                     Face face = Face::TEXT, float align = 0);

enum class Icon {
    PLAY, SETTINGS, TUNE, SAVE, FOLDER, BOLT, TROPHY, LEADERBOARD, EDIT, SHOW, HIDE, SWAP, DASHBOARD, MOON, HELP,
    RESTART, EXIT, WARNING, CHEVRON, BACK, CHECK, REMOVE, ADD, CLOSE, POINTER, SHIFT,
};
void draw_icon(Icon icon, float x, float y, float size_dp, ImU32 color);

// 8-bit red, green, blue and alpha. Textures do not outlive the screens: free
// them in the screen's destructor.
ImTextureID texture_rgba(int width, int height, const void *pixels, bool smooth);
void texture_free(ImTextureID texture);
void draw_image(ImTextureID texture, float x, float y, float w, float h, float radius_dp = 0);

// --- touch ---

// A finger went down and up again at one place inside; it is used up by this.
// Inside a Scroll only what is visible counts.
bool tapped(float x, float y, float w, float h);
struct Pointer {
    bool down, dragging;
    float x, y;             // now
    float start_x, start_y; // where it went down
};
const Pointer &pointer();

// A part of the screen whose contents can be higher than it. The contents are
// drawn from `y - offset` on, between begin() and end().
class Scroll {
public:
    float offset = 0;
    void begin(float x, float y, float w, float h, float content_height);
    void end();
    // Moves so far that this part of the contents is visible.
    void show(float top, float bottom);

private:
    float x_ = 0, y_ = 0, w_ = 0, h_ = 0, content_ = 0;
    float show_top_ = 0, show_bottom_ = -1, drag_start_ = 0;
    bool dragging_ = false;
};

// --- parts of a screen ---

struct Hint {
    std::string button; // empty for the D-pad
    std::string text;
};
std::vector<Hint> default_hints();  // Navigate, Accept, Back

struct Box {
    float x, y, w, h;
};
// SeedlessScreenScaffold: the background, the title with an arrow that goes
// back, and the hints. Returns the place for the contents.
Box scaffold(float width, float height, const std::string &title, const std::string &subtitle,
             const std::vector<Hint> &hints, const std::function<void()> &on_back);
float draw_hints(float width, float height, const std::vector<Hint> &hints); // the height they take

// --- rows of settings ---

// The rows of a settings screen with a cursor that stops at each but the
// headers. Build the rows when the screen opens and after each change: the
// cursor and the scrolling stay.
class RowList {
public:
    void clear();
    void header(const std::string &title);
    void nav(const std::string &title, const std::string &text, std::function<void()> open,
             const std::string &value = "");
    void toggle(const std::string &title, const std::string &text, bool on, std::function<void(bool)> set);
    void choice(const std::string &title, const std::string &text, const std::vector<std::string> &options,
                int selected, std::function<void(int)> set);
    // Left and right change it; so do its two buttons.
    void slider(const std::string &title, const std::string &text, int value, int low, int high, int step,
                const std::string &unit, std::function<void(int)> set);
    void entry(const std::string &title, const std::string &text, const std::string &value, int max_units, bool masked,
               std::function<void(const std::string &)> set);
    // Something else. `draw` gets the place, `accept` may be empty for a row
    // that only shows something: the cursor goes past it.
    void custom(float height_dp, std::function<void(const Box &place, bool selected)> draw,
                std::function<void()> accept, std::function<void(int direction)> change = nullptr);
    // for the row before
    void disable();

    // Moves and changes. Returns the result for what the list does not use:
    // CANCEL and the tabs.
    MenuCursor::Result key(int code);
    void draw(const Box &place);

    // the number of a row among those that the cursor stops at
    int selected() const { return cursor_.index; }
    void select(int index);

private:
    enum Kind { HEADER, NAV, TOGGLE, CHOICE, SLIDER, ENTRY, CUSTOM };
    struct Row {
        Kind kind;
        std::string title, text, value;
        bool enabled = true, on = false, masked = false;
        int number = 0, low = 0, high = 0, step = 1;
        float height_dp = 0;
        std::vector<std::string> options;
        std::function<void()> open;
        std::function<void(bool)> set_on;
        std::function<void(int)> set_number;
        std::function<void(const std::string &)> set_text;
        std::function<void(const Box &, bool)> draw;
    };
    std::vector<Row> rows_;
    std::vector<int> stops_;    // the rows with a cursor
    MenuCursor cursor_;
    Scroll scroll_;
    bool follow_ = true;        // the cursor moved: show its row

    void add(Row row);
    void activate(int row);
    void change(int row, int direction);
    float height(const Row &row, float width) const;
    void draw_row(int number, const Box &place, bool selected);
};
