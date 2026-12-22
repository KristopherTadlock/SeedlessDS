// Between the files of this folder.
#pragma once

#include <ctime>
#include <functional>
#include <string>
#include <vector>

#include "widgets.h"

// On a keyboard, for what the upper button of a pad does: delete or clear.
constexpr int KEY_DELETE = 112;

// --- parts.cpp: what the app draws and widgets.h does not have ---

// Shapes after Material Symbols, as those of Icon.
enum class Symbol {
    FILM, MONITOR, DPAD, GAMEPAD, SPEAKER, CHIP, PAPER, TRASH, KEYBOARD, CODE, DOWNLOAD, INFO, UP, DOWN,
};
void draw_symbol(Symbol symbol, float x, float y, float size_dp, ImU32 color);
// One of them, or an Icon, in the app's square of 38 or 42 dp.
struct Picture {
    Picture(Icon icon) : icon(icon), is_symbol(false) { }
    Picture(Symbol symbol) : symbol(symbol), is_symbol(true) { }
    Icon icon = Icon::PLAY;
    Symbol symbol = Symbol::INFO;
    bool is_symbol;
};
void draw_picture(const Picture &picture, float x, float y, float size_dp, ImU32 color);
void draw_badge(const Picture &picture, float x, float y, float size_dp, ImU32 color);

ImU32 faint(ImU32 color, float strength);
void draw_switch(float right, float middle, bool on);
// The part of a wide display that the contents take.
Box centered(const Box &place, float max_dp);
// Tabs side by side; returns the one that was touched, or -1.
int draw_segments(const Box &place, const std::vector<std::string> &names, int selected);
// The same with names that may not all fit: those around the selected one.
int draw_tabs(const Box &place, const std::vector<std::string> &names, int selected);
// Leaves out hints from the start until the others fit.
std::vector<Hint> fitting(std::vector<Hint> hints, float width);

// A time with SimpleDateFormat's letters y, M, d, H and m, as the texts have it.
std::string date_text(const std::string &pattern, std::time_t time);

// Rows of which only the visible ones are measured and drawn: thousands of
// cheats, or a licence. Its place is a row and not a number of pixels, because
// the height of those above is not known.
class LongList {
public:
    void draw(const Box &place, int count, const std::function<float(int)> &height,
              const std::function<void(int, const Box &)> &draw_row);
    // Moves so far that these rows are visible; the last one is the important one.
    void show(int from, int to);
    void scroll(float pixels) { moved_ += pixels; }
    void scroll_pages(float pages) { pages_ += pages; }
    void to_start();
    int visible() const { return visible_; }    // rows, by the last draw()

private:
    int first_ = 0;
    float shift_ = 0;           // how much of the first row is above the place
    float moved_ = 0, pages_ = 0, last_y_ = 0;
    int show_from_ = 0, show_to_ = -1, visible_ = 1;
    bool dragging_ = false;
};

// A screen that is only read. Up and down move it, left and right by a page.
class ReadingScreen : public Screen {
public:
    void draw(float width, float height) override;
    void key(int code, bool down) override;

protected:
    LongList list_;
    float max_dp_ = 760;

    virtual std::string title() const = 0;
    virtual std::string subtitle() const = 0;
    virtual int count() const = 0;
    virtual float row_height(int row, float width) const = 0;
    virtual void draw_row(int row, const Box &place) const = 0;
    // The tabs above it, for example: returns the place that is left.
    virtual Box head(const Box &place) { return place; }
    virtual void tab(int direction) { list_.scroll_pages(static_cast<float>(direction)); }
};

// Numbers side by side that go up and down: a day, or a date and a time.
struct Spin {
    int value, low, high;
    float width_dp;
    std::vector<std::string> names; // instead of the numbers, from `low` on
    int digits = 1;
};
// `fix` runs after each change, for the days of a month. It may be empty.
void open_spins(const std::string &title, std::vector<Spin> spins, std::function<void(std::vector<Spin> &)> fix,
                std::function<void(const std::vector<Spin> &)> on_ok);

// --- the screens that others of this folder open ---

ScreenPtr make_key_map_screen();
ScreenPtr make_mapping_info_screen();
ScreenPtr make_system_tools_screen();
ScreenPtr make_licenses_screen();
extern std::string licenses_folder;     // tests have another one
