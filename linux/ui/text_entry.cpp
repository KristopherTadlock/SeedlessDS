// Entering a text. Thimsy's Dual Screen plane has a keyboard for the pad and
// the touch screen; the program finds it in the process, where Thimsy loads
// libthimsy-plane. Without it a dialog takes the keys of a real keyboard.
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
        const float w = std::min(dp(360), width - dp(24)), x = (width - w) / 2, y = dp(16);
        const float h = dp(20 + 12 + 40 + 16 + 42 + 16) + line_height(16, Face::TITLE);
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
        } else if (key_is_accept(code)) {
            finish(text_);
        } else if (code == BACKSPACE && !text_.empty()) {
            size_t end = text_.size() - 1;
            while (end > 0 && (text_[end] & 0xc0) == 0x80)
                end--;
            text_.erase(end);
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
