// The touch pointer: an arrow whose tip is the place that is touched, over the
// game for a pad without a touch screen, and over the menus for a mouse. How it
// moves is in src/input.c.
#include <algorithm>
#include <cmath>

#include "app_api.h"
#include "layer.h"
#include "ui.h"
#include "widgets.h"

namespace {

constexpr Uint32 HINT_MS = 5000;
constexpr float HINT_TEXT = 12;

struct Hint {
    bool on = false;
    Uint32 until = 0;
} hint;

int visible()
{
    float x, y;
    int pressed;
    if ((app_pen() != 0) != hint.on) {
        hint.on = !hint.on;
        hint.until = SDL_GetTicks() + HINT_MS;
    }
    return app_pen_place(&x, &y, &pressed);
}

void draw_arrow(float x, float y, bool pressed)
{
    // the tip, down the left side, the notch, and the point at the right
    const ImVec2 tip(x, y), low(x, y + dp(19)), notch(x + dp(5), y + dp(14.5f)), right(x + dp(13.5f), y + dp(13.5f));
    const ImU32 inside = pressed ? color::GREEN : color::WHITE, edge = color::argb(0xff000000);
    ImDrawList *list = ui_list();
    if (pressed) {
        list->AddCircle(tip, dp(9), edge, 0, dp(4));
        list->AddCircle(tip, dp(9), color::GREEN, 0, dp(2));
    }
    // two triangles, because the shape has a corner that points inwards
    list->AddTriangleFilled(tip, notch, low, inside);
    list->AddTriangleFilled(tip, right, notch, inside);
    const ImVec2 line[] = { tip, low, notch, right };
    list->AddPolyline(line, 4, edge, dp(1.6f), ImDrawFlags_Closed);
}

// At the end of the picture that the touch screen leaves free, else away from
// the pointer.
void draw_hint(float width, float height, float pen_y)
{
    const std::string text = tr(STR_linux_pointer_hint);
    const float room = std::min(width - dp(24), dp(420)), high = draw_paragraph(0, 0, room, text, HINT_TEXT, 0);
    const float w = std::min(text_width(text, HINT_TEXT), room), h = high + dp(12), x = (width - w) / 2;
    const rect_t &touch = app_screens()->bottom;
    const float above = dp(8), below = height - dp(8) - h;
    auto covers = [&](float y) {
        return x - dp(10) < touch.x + touch.w && x + w + dp(10) > touch.x && y < touch.y + touch.h && y + h > touch.y;
    };
    const bool down = covers(above) == covers(below) ? pen_y < height / 2 : covers(above);
    const float y = down ? below : above;
    fill(x - dp(10), y, w + dp(20), h, color::argb(0xd01e1d24), 10);
    draw_paragraph(x, y + dp(6), room, text, HINT_TEXT, color::TEXT);
}

void draw(int width, int height)
{
    float x, y;
    int pressed;
    if (!app_pen_place(&x, &y, &pressed))
        return;
    if (hint.on && !ui_is_open() && static_cast<Sint32>(hint.until - SDL_GetTicks()) > 0)
        draw_hint(static_cast<float>(width), static_cast<float>(height), y);
    draw_arrow(x, y, pressed != 0);
}

int never() { return -1; }

}

extern "C" const layer_t pen_layer = { visible, draw, nullptr, never };
