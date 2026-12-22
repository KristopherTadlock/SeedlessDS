#include "menu_cursor.h"

#include <algorithm>
#include <cmath>

bool key_is_accept(int code)
{
    return code == KEY_A || code == KEY_CENTER || code == KEY_ENTER || code == KEY_NUMPAD_ENTER;
}

bool key_is_cancel(int code) { return code == KEY_B || code == KEY_BACK || code == KEY_ESCAPE; }

int key_is_tab(int code)
{
    return code == KEY_L1 || code == KEY_PAGE_UP ? -1 : code == KEY_R1 || code == KEY_PAGE_DOWN ? 1 : 0;
}

void MenuCursor::set_items(int count, int columns)
{
    count_ = std::max(count, 0);
    columns_ = std::max(columns, 1);
    index = std::clamp(index, 0, std::max(count_ - 1, 0));
}

MenuCursor::Result MenuCursor::key(int code)
{
    if (key_is_accept(code))
        return count_ > 0 ? ACCEPT : NONE;
    if (key_is_cancel(code))
        return CANCEL;
    if (int tab = key_is_tab(code))
        return tab < 0 ? TAB_BACK : TAB_ON;
    int step = code == KEY_UP ? -columns_ : code == KEY_DOWN ? columns_ : code == KEY_LEFT ? -1 : code == KEY_RIGHT ? 1 : 0;
    if (step == 0 || count_ == 0)
        return NONE;
    int next = std::clamp(index + step, 0, count_ - 1);
    if (next == index)
        return NONE;
    index = next;
    return MOVED;
}

int StickKeys::move(float x, float y)
{
    constexpr float FAR = 0.5f;
    int now = 0;
    if (std::fabs(x) > FAR || std::fabs(y) > FAR) {
        if (std::fabs(x) > std::fabs(y))
            now = x < 0 ? KEY_LEFT : KEY_RIGHT;
        else
            now = y < 0 ? KEY_UP : KEY_DOWN;
    }
    if (now == held_)
        return 0;
    held_ = now;
    return now;
}
