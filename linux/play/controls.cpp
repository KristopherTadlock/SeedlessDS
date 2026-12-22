#include "controls.h"

#include <algorithm>
#include <cmath>

#include "widgets.h"

float controls_dp(float width, float height) { return std::max(std::min(width, height) / 360.0f, 1.0f); }

// --- places ---

namespace {

enum { START, CENTER, END };

// A box of the app: where it is aligned, its size with the padding, all in dp.
struct Spot {
    int across, down;
    float w, h;
};

float aligned(int side, float room, float size)
{
    return side == START ? 0 : side == CENTER ? (room - size) / 2 : room - size;
}

}

void Controls::place(const settings_t &settings, const ControlLayout &layout, float width, float height, bool main,
                     bool editing)
{
    groups = {};
    buttons.clear();
    dp = controls_dp(width, height);

    float left = 0, top = 0, middle_x = 0, middle_y = 0, scale = 1;
    ControlGroup group = DPAD;
    // Puts the box at its place and returns whether it is shown.
    auto begin = [&](ControlGroup which, const Spot &spot) {
        const ControlLayout::Place &moved = layout.controls[which];
        if (!editing && layout.hidden.count(control_ids[which]) != 0)
            return false;
        const float w = spot.w * dp, h = spot.h * dp;
        group = which;
        scale = moved.scale;
        left = aligned(spot.across, width, w) + moved.x * dp;
        top = aligned(spot.down, height, h) + moved.y * dp;
        middle_x = left + w / 2;
        middle_y = top + h / 2;
        // it grows around its middle
        groups[which] = { true, { middle_x - w * scale / 2, middle_y - h * scale / 2, w * scale, h * scale } };
        return true;
    };
    // The place of a button in the box, in dp.
    auto add = [&](Button::Kind kind, int number, float x, float y, float w, float h) {
        const float px = left + x * dp, py = top + y * dp;
        buttons.push_back({ kind, group, number,
                            { middle_x + (px - middle_x) * scale, middle_y + (py - middle_y) * scale, w * dp * scale,
                              h * dp * scale },
                            scale });
    };

    if (main) {
        if (begin(LEFT, { START, START, 88, 68 }))
            add(Button::KEY, DS_L, 12, 12, 64, 44);
        if (begin(RIGHT, { END, START, 88, 68 }))
            add(Button::KEY, DS_R, 12, 12, 64, 44);
        if (begin(DPAD, { START, END, 188, 188 }))
            add(Button::DIRECTIONS, 0, 16, 16, 156, 156);
        if (begin(FACE, { END, END, 200, 200 })) {
            add(Button::KEY, DS_X, 16 + 56, 16, 56, 56);
            add(Button::KEY, DS_Y, 16, 16 + 56, 56, 56);
            add(Button::KEY, DS_A, 16 + 112, 16 + 56, 56, 56);
            add(Button::KEY, DS_B, 16 + 56, 16 + 112, 56, 56);
        }
        if (settings.show_start_select && begin(START_SELECT, { CENTER, END, 208, 54 })) {
            add(Button::KEY, DS_SELECT, 0, 0, 96, 34);
            add(Button::KEY, DS_START, 96 + 16, 0, 96, 34);
        }
    }

    int functions[3], count = 0;
    for (int function : { settings.extra_function_1, settings.extra_function_2, settings.extra_function_3 })
        if (function != 0)
            functions[count++] = function;
    const float tall = static_cast<float>(count) * 58 - 8;
    if (count > 0 && begin(EXTRA, { END, CENTER, 54, tall }))
        for (int i = 0; i < count; i++)
            add(Button::FUNCTION, functions[i], 0, static_cast<float>(i) * 58, 50, 50);

    static const Spot places[] = {
        { CENTER, START, 64, 64 }, { CENTER, END, 64, 64 }, { START, CENTER, 64, 64 }, { END, CENTER, 64, 64 },
    };
    const int place = settings.menu_button_pos;
    if (place != 4 && begin(MENU_BUTTON, places[place >= 1 && place <= 3 ? place : 0]))
        add(Button::MENU, 0, 8, 8, 48, 48);
}

int Controls::at(float x, float y) const
{
    for (size_t i = buttons.size(); i > 0; i--)
        if (buttons[i - 1].area.has(x, y))
            return static_cast<int>(i - 1);
    // Compose gives a small button the touches around it, up to 48 dp.
    int best = -1;
    float nearest = 0;
    for (size_t i = buttons.size(); i > 0; i--) {
        const Area &a = buttons[i - 1].area;
        const float smallest = 48 * dp * buttons[i - 1].scale;
        const float more_x = std::max(smallest - a.w, 0.0f) / 2, more_y = std::max(smallest - a.h, 0.0f) / 2;
        if (!Area{ a.x - more_x, a.y - more_y, a.w + more_x * 2, a.h + more_y * 2 }.has(x, y))
            continue;
        const float away = std::hypot(std::max({ a.x - x, x - a.x - a.w, 0.0f }), std::max({ a.y - y, y - a.y - a.h, 0.0f }));
        if (best < 0 || away < nearest) {
            best = static_cast<int>(i - 1);
            nearest = away;
        }
    }
    return best;
}

uint32_t controls_directions(const Area &pad, float x, float y, bool no_diagonals)
{
    if (pad.w <= 0 || pad.h <= 0)
        return 0;
    constexpr float REST = 0.16f, FAR = 0.34f;
    const float dx = (x - pad.x - pad.w / 2) / (pad.w / 2), dy = (y - pad.y - pad.h / 2) / (pad.h / 2);
    const float across = std::fabs(dx), down = std::fabs(dy);
    if (across < REST && down < REST)
        return 0;
    bool vertical = down >= FAR, horizontal = across >= FAR;
    if (no_diagonals) {
        vertical = down >= across;
        horizontal = !vertical;
    }
    return (vertical ? dy < 0 ? 1u << DS_UP : 1u << DS_DOWN : 0u)
        | (horizontal ? dx < 0 ? 1u << DS_LEFT : 1u << DS_RIGHT : 0u);
}

// --- drawing ---

namespace {

struct Look {
    ImU32 rest, pressed, text;
};

ImU32 faded(ImU32 color, float alpha)
{
    const float strength = static_cast<float>(color >> IM_COL32_A_SHIFT & 255) * alpha;
    return (color & ~IM_COL32_A_MASK) | static_cast<ImU32>(strength + 0.5f) << IM_COL32_A_SHIFT;
}

// padColors()
Look look_of(int style)
{
    switch (style) {
    case 1: return { color::argb(0xffe8e8f0), color::argb(0xffffffff), color::argb(0xff222233) };
    case 2: return { color::argb(0x33101018), color::argb(0x66ffffff), color::WHITE };
    default: return { color::argb(0xff222233), color::argb(0xffddddee), color::WHITE };
    }
}

ImVec2 middle_of(const Area &a) { return ImVec2(a.x + a.w / 2, a.y + a.h / 2); }

// `size` is in dp, as large as the app's letters of 13 sp
void arrow(const Area &a, int direction, float size, ImU32 color)
{
    const ImVec2 c = middle_of(a);
    const float long_side = dp(size) * 0.38f, half = dp(size) * 0.38f;
    switch (direction) {
    case DS_UP:
        ui_list()->AddTriangleFilled(ImVec2(c.x, c.y - long_side), ImVec2(c.x + half, c.y + long_side),
                                     ImVec2(c.x - half, c.y + long_side), color);
        break;
    case DS_DOWN:
        ui_list()->AddTriangleFilled(ImVec2(c.x, c.y + long_side), ImVec2(c.x - half, c.y - long_side),
                                     ImVec2(c.x + half, c.y - long_side), color);
        break;
    case DS_LEFT:
        ui_list()->AddTriangleFilled(ImVec2(c.x - long_side, c.y), ImVec2(c.x + long_side, c.y - half),
                                     ImVec2(c.x + long_side, c.y + half), color);
        break;
    default:
        ui_list()->AddTriangleFilled(ImVec2(c.x + long_side, c.y), ImVec2(c.x - long_side, c.y + half),
                                     ImVec2(c.x - long_side, c.y - half), color);
        break;
    }
}

const char *key_text(int key)
{
    switch (key) {
    case DS_A: return tr(STR_button_a);
    case DS_B: return tr(STR_button_b);
    case DS_X: return tr(STR_button_x);
    case DS_Y: return tr(STR_button_y);
    case DS_L: return tr(STR_button_l);
    case DS_R: return tr(STR_button_r);
    case DS_START: return tr(STR_common_start);
    default: return tr(STR_common_select);
    }
}

// The three functions whose signs the app's fonts do not have are drawn.
void function_sign(int function, const Area &a, float size, ImU32 color)
{
    const char *text = nullptr;
    const ImVec2 c = middle_of(a);
    const float icon = size * 1.4f;
    switch (function) {
    case SPECIAL_FAST_FORWARD: text = tr(STR_menu_ff); break;
    case SPECIAL_QUICK_SAVE: text = tr(STR_menu_qs); break;
    case SPECIAL_QUICK_LOAD: text = tr(STR_menu_ql); break;
    case SPECIAL_SWAP_SCREENS: draw_icon(Icon::SWAP, c.x - dp(icon) / 2, c.y - dp(icon) / 2, icon, color); return;
    case SPECIAL_SWAP_LAYOUTS: text = tr(STR_menu_1_2); break;
    case SPECIAL_TOUCH_CONTROLS: {
        const float half = dp(size) * 0.42f;
        outline(c.x - half, c.y - half, half * 2, half * 2, color, size * 0.11f);
        return;
    }
    case SPECIAL_MICROPHONE_NOISE: text = tr(STR_menu_mic); break;
    case SPECIAL_CYCLE_LAYOUTS: draw_icon(Icon::RESTART, c.x - dp(icon) / 2, c.y - dp(icon) / 2, icon, color); return;
    case SPECIAL_RAPID_FIRE: text = tr(STR_menu_tb); break;
    default: text = tr(STR_unknown_symbol); break;
    }
    draw_text_in(a.x, a.y, a.w, a.h, text, size, color, Face::BOLD);
}

void draw_button(const Button &button, const Look &look, float alpha, bool pressed)
{
    const Area &a = button.area;
    const float text = 13 * button.scale;
    const ImU32 color = faded(pressed ? look.pressed : look.rest, alpha), sign = faded(look.text, alpha);
    if (button.kind == Button::FUNCTION) {
        fill(a.x, a.y, a.w, a.h, color, 8 * button.scale);
        function_sign(button.number, a, text, sign);
        return;
    }
    if (button.group == FACE)
        ui_list()->AddCircleFilled(middle_of(a), a.w / 2, color);
    else
        fill(a.x, a.y, a.w, a.h, color, (button.group == START_SELECT ? 16.0f : 10.0f) * button.scale);
    draw_text_in(a.x, a.y, a.w, a.h, key_text(button.number), text, sign, Face::BOLD);
}

void draw_directions(const Button &pad, const Look &look, float alpha, uint32_t keys)
{
    static const float places[4][2] = { { 1, 0 }, { 1, 2 }, { 0, 1 }, { 2, 1 } };
    const float size = pad.area.w / 3;
    for (int direction = DS_UP; direction <= DS_RIGHT; direction++) {
        const Area cap = { pad.area.x + places[direction][0] * size, pad.area.y + places[direction][1] * size, size,
                           size };
        fill(cap.x, cap.y, size, size, faded(keys & 1u << direction ? look.pressed : look.rest, alpha), 8 * pad.scale);
        arrow(cap, direction, 13 * pad.scale, faded(look.text, alpha));
    }
}

void draw_menu(const Button &button, float alpha)
{
    const ImVec2 c = middle_of(button.area);
    ui_list()->AddCircleFilled(c, button.area.w / 2, faded(color::argb(0x55000000), alpha));
    // Icons.Filled.Menu: three lines of 18 in a square of 24
    const float unit = dp(button.scale);
    const ImU32 white = faded(color::argb(0xe6ffffff), alpha);
    for (float y : { -6.0f, -1.0f, 4.0f })
        ui_list()->AddRectFilled(ImVec2(c.x - 9 * unit, c.y + y * unit), ImVec2(c.x + 9 * unit, c.y + (y + 2) * unit),
                                 white);
}

}

void controls_draw(const Controls &controls, const settings_t &settings, uint32_t keys, uint32_t functions,
                   const ControlLayout *editing)
{
    const Look look = look_of(settings.pad_style);
    const float alpha = std::clamp(settings.controls_alpha, 0.0f, 1.0f);
    for (const Button &button : controls.buttons) {
        const bool hidden = editing != nullptr && editing->hidden.count(control_ids[button.group]) != 0;
        const float shown = hidden ? 0.35f : 1.0f;
        switch (button.kind) {
        case Button::DIRECTIONS: draw_directions(button, look, alpha * shown, keys); break;
        case Button::KEY: draw_button(button, look, alpha * shown, (keys & 1u << button.number) != 0); break;
        case Button::FUNCTION:
            draw_button(button, look, alpha * shown,
                        button.number > 0 && button.number < 32 && (functions & 1u << button.number) != 0);
            break;
        case Button::MENU: draw_menu(button, shown); break;
        }
    }
}
