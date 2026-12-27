// Entering a text. Thimsy's Dual Screen plane has a keyboard for the pad and
// the touch screen; the program finds it in the process, where Thimsy loads
// libthimsy-plane. Without it the dialog has a keyboard of its own, and takes
// the keys of a real one too.
#include <algorithm>
#include <cstring>

#include <dlfcn.h>

#include "internal.h"

namespace {

constexpr int ENTER_KEY = KEY_ENTER, BACKSPACE = 67;
constexpr int PLANE_TEXT = 0, PLANE_PASSWORD = 1;
constexpr int PLANE_NONE = -1, PLANE_COMMIT = 1, PLANE_CANCEL = 2; // 0: shown
constexpr int POLL_MS = 50;

// thimsy/plane.h, version 2
struct Plane {
    int (*ready)(void);
    int (*open)(int type);
    int (*open_text)(int type, const char *text); // newer: with a text to change
    int (*poll)(char *text, unsigned long room);
    void (*close)(void);

    Plane()
    {
        find(ready, "thimsy_plane_ready");
        find(open, "thimsy_plane_osk_open");
        find(open_text, "thimsy_plane_osk_open_text");
        find(poll, "thimsy_plane_osk_poll");
        find(close, "thimsy_plane_osk_close");
    }
    bool usable() const
    {
        return ready != nullptr && (open != nullptr || open_text != nullptr) && poll != nullptr && close != nullptr
            && ready() != 0;
    }
    bool show(int type, const std::string &text) const
    {
        return open_text != nullptr ? open_text(type, text.c_str()) != 0 : open(type) != 0;
    }

private:
    template <typename Function>
    static void find(Function &function, const char *name)
    {
        function = reinterpret_cast<Function>(dlsym(RTLD_DEFAULT, name));
    }
};

// The keys of the dialog: four rows of ten letters, and one of wider keys.
constexpr int COLUMNS = 10, LETTER_ROWS = 4;
enum Page { SMALL, CAPITALS, SIGNS };
const char *const pages[][LETTER_ROWS] = {
    { "1234567890", "qwertyuiop", "asdfghjkl'", "zxcvbnm,.-" },
    { "1234567890", "QWERTYUIOP", "ASDFGHJKL\"", "ZXCVBNM!?_" },
    { "1234567890", "!@#$%^&*()", "-_=+[]{}\\|", ";:'\"<>/?~`" },
};
enum WideKey { SHIFT_KEY, SIGNS_KEY, SPACE_KEY, DELETE_KEY, CANCEL_KEY, OK_KEY, WIDE_KEYS };
constexpr float wide_from[WIDE_KEYS + 1] = { 0, 1, 2.5f, 4.5f, 5.5f, 8, 10 }; // in columns

int wide_key_at(float column)
{
    int key = 0;
    while (key + 1 < WIDE_KEYS && column >= wide_from[key + 1])
        key++;
    return key;
}

int units_of(unsigned char first) { return first >= 0xf0 ? 2 : 1; } // a pair in UTF-16

// The start of the text that fits, without line breaks.
std::string limited(const std::string &text, int max_units)
{
    std::string out;
    int units = 0;
    for (size_t i = 0; i < text.size();) {
        size_t length = 1;
        while (i + length < text.size() && (text[i + length] & 0xc0) == 0x80)
            length++;
        unsigned char c = static_cast<unsigned char>(text[i]);
        if (c >= 32 && c != 127) {
            units += units_of(c);
            if (units > max_units)
                break;
            out += text.substr(i, length);
        }
        i += length;
    }
    return out;
}

class TextDialog : public Screen {
public:
    TextDialog(std::string title, const std::string &text, int max_units, bool masked,
               std::function<void(const std::string &)> on_text)
        : title_(std::move(title)), text_(limited(text, max_units)), max_units_(max_units), masked_(masked),
          on_text_(std::move(on_text))
    {
        // A password that is there is not shown again, so it starts empty.
        if (masked)
            text_.clear();
        shown_ = plane_.usable() && plane_.show(masked ? PLANE_PASSWORD : PLANE_TEXT, text_);
        if (!shown_)
            SDL_StartTextInput();
    }

    ~TextDialog() override
    {
        if (shown_)
            plane_.close();
        else
            SDL_StopTextInput();
        std::fill(text_.begin(), text_.end(), '\0');
    }

    bool is_dialog() const override { return true; }

    void draw(float width, float height) override
    {
        // The plane's keyboard is at the bottom, or on the other screen.
        const float w = std::min(dp(shown_ ? 360 : 440), width - dp(shown_ ? 24 : 16)), x = (width - w) / 2;
        const float y = dp(shown_ ? 16 : 8), above = dp(20 + 12 + 40 + 12) + line_height(16, Face::TITLE);
        const float room = (height - y * 2 - above - dp(12)) / (LETTER_ROWS + 1);
        const float key_h = std::clamp(room, dp(20), dp(44));
        const float h = shown_ ? above + dp(4 + 42 + 16) : above + key_h * (LETTER_ROWS + 1) + dp(12);
        fill(x, y, w, h, color::SURFACE, 17);
        outline(x, y, w, h, color::LINE, 1, 17);
        draw_text(x + dp(20), y + dp(20), title_, 16, color::TEXT, Face::TITLE, w - dp(40));
        const float field = y + dp(20 + 12) + line_height(16, Face::TITLE), inner = w - dp(40);
        fill(x + dp(20), field, inner, dp(40), color::SURFACE2, 10);
        outline(x + dp(20), field, inner, dp(40), color::GREEN, 1, 10);
        std::string seen;
        if (masked_) {
            for (char c : text_)
                if ((c & 0xc0) != 0x80)
                    seen += "\xe2\x80\xa2";
        } else {
            seen = text_;
        }
        // the end of a long text is what is being typed
        while (!seen.empty() && text_width(seen, 14) > inner - dp(24)) {
            size_t first = 1;
            while (first < seen.size() && (seen[first] & 0xc0) == 0x80)
                first++;
            seen.erase(0, first);
        }
        const float line = line_height(14), text_y = field + (dp(40) - line) / 2;
        float end = seen.empty() ? 0 : draw_text(x + dp(32), text_y, seen, 14, color::TEXT);
        fill(x + dp(32) + end + dp(1), text_y, dp(1.5f), line, color::GREEN);

        if (!shown_) {
            draw_keys(x + dp(12), field + dp(40 + 12), w - dp(24), key_h);
            return;
        }
        const float by = field + dp(40 + 16), wide = (inner - dp(10)) / 2;
        button(x + dp(20), by, wide, tr(STR_common_cancel), color::SURFACE2);
        button(x + dp(30) + wide, by, wide, tr(STR_common_ok), color::GREEN);
        if (tapped(x + dp(20), by, wide, dp(42)))
            ui_pop(this);
        else if (tapped(x + dp(30) + wide, by, wide, dp(42)))
            finish(text_);
    }

    void key(int code, bool down) override
    {
        // The pad moves on the plane's keyboard while that is there.
        if (!down || (shown_ && code != KEY_BACK && code != KEY_ESCAPE))
            return;
        if (key_is_cancel(code)) {
            ui_pop(this);
            return;
        }
        switch (code) {
        case KEY_START:
        case KEY_ENTER:
        case KEY_NUMPAD_ENTER:
            finish(text_);
            return;
        case KEY_A:
        case KEY_CENTER:
            if (row_ < LETTER_ROWS)
                letter(row_, column_);
            else
                wide(wide_key_at(static_cast<float>(column_)));
            return;
        case KEY_X:
        case BACKSPACE:
            erase();
            return;
        case KEY_Y:
            wide(SHIFT_KEY);
            return;
        case KEY_UP: row_ = (row_ + LETTER_ROWS) % (LETTER_ROWS + 1); break;
        case KEY_DOWN: row_ = (row_ + 1) % (LETTER_ROWS + 1); break;
        case KEY_LEFT: sideways(-1); break;
        case KEY_RIGHT: sideways(1); break;
        default: break;
        }
    }

    int next_ms() override
    {
        char text[1024];
        if (!shown_)
            return -1;
        int state = plane_.poll(text, sizeof text);
        text[sizeof text - 1] = 0;
        if (state == PLANE_COMMIT)
            finish(text);
        else if (state == PLANE_CANCEL || state == PLANE_NONE)
            ui_pop(this);
        memset(text, 0, sizeof text);
        return POLL_MS;
    }

    void typed(const char *text)
    {
        if (!shown_)
            text_ = limited(text_ + text, max_units_);
    }

private:
    Plane plane_;
    std::string title_, text_;
    int max_units_;
    bool masked_, shown_ = false;
    std::function<void(const std::string &)> on_text_;
    Page page_ = SMALL;
    int row_ = 1, column_ = 0;  // the selected key; of a wide one a column it covers

    void erase()
    {
        if (text_.empty())
            return;
        size_t end = text_.size() - 1;
        while (end > 0 && (text_[end] & 0xc0) == 0x80)
            end--;
        text_.erase(end);
    }

    void letter(int row, int column)
    {
        const char text[2] = { pages[page_][row][column], 0 };
        typed(text);
        if (page_ == CAPITALS) // for one letter, as on a phone
            page_ = SMALL;
    }

    void wide(int key)
    {
        switch (key) {
        case SHIFT_KEY: page_ = page_ == CAPITALS ? SMALL : CAPITALS; break;
        case SIGNS_KEY: page_ = page_ == SIGNS ? SMALL : SIGNS; break;
        case SPACE_KEY: typed(" "); break;
        case DELETE_KEY: erase(); break;
        case CANCEL_KEY: ui_pop(this); break;
        case OK_KEY: finish(text_); break;
        }
    }

    // To the next key; the wide ones take one step each.
    void sideways(int step)
    {
        const int before = wide_key_at(static_cast<float>(column_));
        do {
            column_ = (column_ + step + COLUMNS) % COLUMNS;
        } while (row_ == LETTER_ROWS && wide_key_at(static_cast<float>(column_)) == before);
    }

    // One key; returns whether it was touched.
    static bool draw_key(float x, float y, float w, float h, ImU32 color, bool selected)
    {
        const float gap = dp(2);
        fill(x + gap, y + gap, w - gap * 2, h - gap * 2, color, 7);
        if (selected)
            outline(x + gap, y + gap, w - gap * 2, h - gap * 2, color::RED, 2, 7);
        return tapped(x, y, w, h);
    }

    void draw_keys(float x, float y, float w, float key_h)
    {
        const float key_w = w / COLUMNS, size = std::min(15.0f, key_h / dp(1) * 0.55f);
        int touched_row = -1, touched = 0;
        for (int row = 0; row < LETTER_ROWS; row++) {
            for (int column = 0; column < COLUMNS; column++) {
                const float at = x + key_w * static_cast<float>(column), top = y + key_h * static_cast<float>(row);
                if (draw_key(at, top, key_w, key_h, color::SURFACE2, row == row_ && column == column_))
                    touched_row = row, touched = column;
                draw_text_in(at, top, key_w, key_h, std::string(1, pages[page_][row][column]), size, color::TEXT);
            }
        }
        const float top = y + key_h * LETTER_ROWS;
        const int selected = row_ == LETTER_ROWS ? wide_key_at(static_cast<float>(column_)) : -1;
        for (int key = 0; key < WIDE_KEYS; key++) {
            const float at = x + key_w * wide_from[key], wide = key_w * (wide_from[key + 1] - wide_from[key]);
            const bool on = (key == SHIFT_KEY && page_ == CAPITALS) || (key == SIGNS_KEY && page_ == SIGNS);
            if (draw_key(at, top, wide, key_h, key == OK_KEY ? color::GREEN : on ? color::GREEN_DIM : color::SURFACE3,
                         key == selected))
                touched_row = LETTER_ROWS, touched = key;
            const float icon = std::min(18.0f, key_h / dp(1) * 0.6f);
            if (key == SHIFT_KEY || key == DELETE_KEY)
                draw_icon(key == SHIFT_KEY ? Icon::SHIFT : Icon::BACK, at + (wide - dp(icon)) / 2,
                          top + (key_h - dp(icon)) / 2, icon, on ? color::GREEN : color::TEXT);
            else
                draw_text_in(at + dp(3), top, wide - dp(6), key_h, key == SIGNS_KEY ? "#+=" : key == SPACE_KEY
                             ? tr(STR_linux_space) : tr(key == OK_KEY ? STR_common_ok : STR_common_cancel),
                             std::min(size, 12.5f), color::TEXT, Face::BOLD);
        }
        // the last thing here: it may close the dialog
        if (touched_row >= 0 && touched_row < LETTER_ROWS) {
            row_ = touched_row;
            column_ = touched;
            letter(touched_row, touched);
            ui_redraw();
        } else if (touched_row == LETTER_ROWS) {
            wide(touched);
            ui_redraw();
        }
    }

    static void button(float x, float y, float w, const std::string &text, ImU32 color)
    {
        fill(x, y, w, dp(42), color, 12);
        draw_text_in(x + dp(8), y, w - dp(16), dp(42), text, 13, color::WHITE, Face::BOLD);
    }

    void finish(const std::string &text)
    {
        std::function<void(const std::string &)> on_text = std::move(on_text_);
        std::string result = limited(text, max_units_);
        ui_pop(this);
        if (on_text)
            on_text(result);
        std::fill(result.begin(), result.end(), '\0');
    }
};

}

bool text_entry_event(Screen *top, const SDL_Event *event)
{
    TextDialog *dialog = dynamic_cast<TextDialog *>(top);
    if (dialog == nullptr || event->type != SDL_TEXTINPUT)
        return false;
    dialog->typed(event->text.text);
    return true;
}

void ui_enter_text(const std::string &title, const std::string &text, int max_units, bool masked,
                   std::function<void(const std::string &)> on_text)
{
    ui_push(std::make_unique<TextDialog>(title, text, max_units, masked, std::move(on_text)));
}
