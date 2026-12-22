// A screen of the program and the stack of open ones. Everything is for the
// main thread. A screen draws with widgets.h.
#pragma once

#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "model/menu_cursor.h"
#include "strings_table.h"

class Screen {
public:
    virtual ~Screen() = default;

    // The whole screen, in pixels from the top left. It is called only after
    // something happened (a key, a touch, ui_redraw()), not all the time.
    virtual void draw(float width, float height) = 0;

    // A key of menu_cursor.h as it goes down and up; a direction that is held
    // comes again and again as down. The end of a press may come without its
    // start, when another screen had that. A screen may open and close others,
    // also itself, from here and from draw().
    virtual void key(int code, bool down) = 0;

    // Called while the screen is the upper one, every few milliseconds: the
    // time until it wants draw(), -1 for never.
    virtual int next_ms() { return -1; }

    // Takes keys as they are, without the repeats: to choose one for a function.
    virtual bool captures() const { return false; }

    // Shows the game and the layers around it (the editor of the controls).
    virtual bool see_through() const { return false; }

    // Drawn over the screen below, which gets dark.
    virtual bool is_dialog() const { return false; }
};

using ScreenPtr = std::unique_ptr<Screen>;

void ui_push(ScreenPtr screen);
void ui_pop(Screen *screen);    // the screen and what is over it
void ui_close_all();            // back to the game
void ui_redraw();

// A line at the bottom for a few seconds.
void ui_message(const std::string &text);

// Dialogs. The function runs after the dialog is gone.
void ui_confirm(const std::string &title, const std::string &text, const std::string &yes, bool danger,
                std::function<void()> on_yes);
void ui_choice(const std::string &title, const std::vector<std::string> &options, int selected,
               std::function<void(int)> on_choice);
// With the keyboard of Thimsy's Dual Screen plane where it is there, else a
// dialog for a real keyboard. The limit is in UTF-16 units, as in the app.
void ui_enter_text(const std::string &title, const std::string &text, int max_units, bool masked,
                   std::function<void(const std::string &)> on_text);

// --- texts ---

const char *tr(string_id_t id);
bool tr_is_chinese();

// One argument of a text: %1$d, %2$s, %.2f and so on.
class TextArgument {
public:
    TextArgument(int value) : kind_(NUMBER), number_(value) { }
    TextArgument(long value) : kind_(NUMBER), number_(value) { }
    TextArgument(long long value) : kind_(NUMBER), number_(value) { }
    TextArgument(double value) : kind_(REAL), real_(value) { }
    TextArgument(const char *value) : kind_(TEXT), text_(value) { }
    TextArgument(const std::string &value) : kind_(TEXT), text_(value) { }
    std::string format(const std::string &flags, char conversion) const;

private:
    enum { NUMBER, REAL, TEXT } kind_;
    long long number_ = 0;
    double real_ = 0;
    std::string text_;
};

std::string format_text(const char *text, const std::vector<TextArgument> &arguments);

template <typename... Arguments>
std::string trf(string_id_t id, const Arguments &...arguments)
{
    return format_text(tr(id), { TextArgument(arguments)... });
}

const char *tr_plural(plural_id_t id, long long count);

// The count chooses the form; it is an argument too only when it is given again.
template <typename... Arguments>
std::string trn(plural_id_t id, long long count, const Arguments &...arguments)
{
    return format_text(tr_plural(id, count), { TextArgument(arguments)... });
}
