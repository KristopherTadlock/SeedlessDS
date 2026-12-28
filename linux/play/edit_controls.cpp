// The editor of EmulatorScreen.kt ("Edit controls"): the two screens and the
// touch controls are dragged and sized over the game's last picture. The app
// has it for touch only; here each step has a button too, whose letter stands
// next to what it does.
#include <algorithm>
#include <cmath>
#include <vector>

#include "app_api.h"
#include "controls.h"
#include "parts.h"
#include "widgets.h"

namespace {

constexpr Uint32 HOLD_MS = 400, HOLD_STEP_MS = 60;
constexpr float STEP_DP = 2, FAST_STEP_DP = 8, SIZE_STEP = 0.05f;
constexpr int FAST_AFTER = 8;       // steps of a direction that is held
constexpr float SCREEN_LEAST = 0.25f, SCREEN_MOST = 1, CONTROL_LEAST = 0.5f, CONTROL_MOST = 2;

constexpr float TOP = 68, GLYPH = 17, HANDLE = 40, BUTTON_H = 42, BUTTON_PAD = 10, MARGIN = 3, PANEL_PAD = 6;
constexpr float SIZE_W = 300, SIZE_H = 76, SIZE_PAD = 12, EYE = 34;

constexpr int NONE = -1, TOP_SCREEN = 0, BOTTOM_SCREEN = 1, FIRST_CONTROL = 2;

std::string upper(std::string text)
{
    for (char &c : text)
        if (c >= 'a' && c <= 'z')
            c = static_cast<char>(c - 'a' + 'A');
    return text;
}

float glyph_width(const std::string &name) { return std::max(dp(GLYPH), text_width(name, 9, Face::BOLD) + dp(8)); }

// A key's name in a circle, or in a longer shape. Returns its width.
float draw_glyph(float x, float middle, const std::string &name)
{
    const float w = glyph_width(name), h = dp(GLYPH);
    fill(x, middle - h / 2, w, h, color::SURFACE3, GLYPH / 2);
    draw_text_in(x, middle - h / 2, w, h, name, 9, color::TEXT2, Face::BOLD);
    return w;
}

void panel(const Area &a)
{
    fill(a.x, a.y, a.w, a.h, color::argb(0xf21e1d24), 14); // the surface at 95 %
    outline(a.x, a.y, a.w, a.h, color::LINE, 1, 14);
}

// dashedOutline()
void dashes(const Area &a, bool selected)
{
    const float line = dp(selected ? 3 : 1.5f), on = selected ? 16 : 9, off = 9;
    const ImU32 color = selected ? color::EXTERNAL_EDIT : color::argb(0x59ffc107);
    if (a.w <= line * 2 || a.h <= line * 2)
        return;
    ImDrawList *list = ui_list();
    list->PathRect(ImVec2(a.x + line / 2, a.y + line / 2), ImVec2(a.x + a.w - line / 2, a.y + a.h - line / 2), dp(10));
    std::vector<ImVec2> points(list->_Path.Data, list->_Path.Data + list->_Path.Size);
    list->PathClear();
    points.push_back(points.front());

    bool drawing = true;
    float left = on; // of this dash or gap
    for (size_t i = 0; i + 1 < points.size(); i++) {
        ImVec2 at = points[i];
        const ImVec2 end = points[i + 1];
        float length = std::hypot(end.x - at.x, end.y - at.y);
        while (length > 0) {
            const float part = std::min(length, left);
            const ImVec2 next = part >= length ? end : ImVec2(at.x + (end.x - at.x) * part / length,
                                                              at.y + (end.y - at.y) * part / length);
            if (drawing)
                list->AddLine(at, next, color, line);
            at = next;
            length -= part;
            left -= part;
            if (left <= 0) {
                drawing = !drawing;
                left = drawing ? on : off;
            }
        }
    }
}

class EditControls : public Screen {
public:
    EditControls()
    {
        layout_.load(app_prefs_folder(), app_settings()->layout);
        if (!app_has_touch()) {
            selected_ = TOP_SCREEN;
            with_pad_ = true;
        }
    }

    // Also when it is closed in another way than with its buttons.
    ~EditControls() override
    {
        if (moved_)
            app_layout_changed();
    }

    void draw(float width, float height) override
    {
        width_ = width;
        height_ = height;
        place();
        const Action action = touch();
        place();

        fill(0, 0, width, height, color::argb(0x66000000));
        for (int item : { TOP_SCREEN, BOTTOM_SCREEN }) {
            const Area a = area(item);
            if (a.w <= 0)
                continue;
            dashes(a, selected_ == item);
            draw_text_in(a.x, a.y, a.w, a.h, tr(item == TOP_SCREEN ? STR_common_top_2 : STR_common_bottom_2), 12,
                         color::EXTERNAL_EDIT, Face::BOLD);
        }
        controls_draw(controls_, *app_settings(), 0, 0, &layout_);
        for (int item = FIRST_CONTROL; item < FIRST_CONTROL + CONTROL_GROUPS; item++)
            if (there(item))
                dashes(area(item), selected_ == item);
        draw_bar();
        if (selected_ != NONE)
            draw_size();
        run(action);
    }

    void key(int code, bool down) override
    {
        with_pad_ = true;
        if (!down) {
            if (code == size_key_)
                size_key_ = 0;
            if (code == direction_)
                direction_ = 0;
            return;
        }
        switch (code) {
        case KEY_LEFT: step(code, -1, 0); return;
        case KEY_RIGHT: step(code, 1, 0); return;
        case KEY_UP: step(code, 0, -1); return;
        case KEY_DOWN: step(code, 0, 1); return;
        case KEY_X:
        case KEY_Y:
            size_key_ = code;
            size_at_ = SDL_GetTicks() + HOLD_MS;
            size_step(code == KEY_X ? -1 : 1);
            return;
        case KEY_SELECT: run(HIDE); return;
        case KEY_START: run(RESET); return;
        case KEY_GUIDE: run(CANCEL); return;
        default: break;
        }
        if (key_is_accept(code))
            run(SAVE);
        else if (key_is_cancel(code))
            run(CANCEL);
        else if (key_is_tab(code) != 0)
            select_next(key_is_tab(code));
    }

    int next_ms() override
    {
        if (size_key_ == 0)
            return -1;
        const int left = static_cast<int>(static_cast<Sint32>(size_at_ - SDL_GetTicks()));
        if (left > 0)
            return left;
        size_at_ = SDL_GetTicks() + HOLD_STEP_MS;
        size_step(size_key_ == KEY_X ? -1 : 1);
        return 0;
    }

private:
    enum Action { NOTHING, SAVE, RESET, CANCEL, HIDE };
    enum Grab { FREE, EMPTY, ITEM, BAR, SIZE };

    ControlLayout layout_;
    Controls controls_;
    int selected_ = NONE;
    bool moved_ = false;            // the screens are not where the file has them
    float width_ = 0, height_ = 0;
    float bar_x_ = 0, bar_y_ = 0;   // how far the toolbar was dragged
    bool with_pad_ = false;         // the last to do something was not a finger

    Area bar_, handle_, buttons_[3], size_, slider_, eye_;

    Grab grab_ = FREE;
    int item_ = NONE;               // what the finger went down on
    float last_x_ = 0, last_y_ = 0;

    int direction_ = 0, steps_ = 0;
    int size_key_ = 0;
    Uint32 size_at_ = 0;

    // --- what can be moved ---

    bool there(int item) const
    {
        const screens_t *screens = app_screens();
        if (item == TOP_SCREEN)
            return screens->top.w > 0;
        if (item == BOTTOM_SCREEN)
            return screens->bottom.w > 0;
        return controls_.groups[static_cast<size_t>(item - FIRST_CONTROL)].there;
    }

    Area area(int item) const
    {
        const screens_t *screens = app_screens();
        if (item >= FIRST_CONTROL)
            return controls_.groups[static_cast<size_t>(item - FIRST_CONTROL)].area;
        const rect_t &r = item == TOP_SCREEN ? screens->top : screens->bottom;
        return { r.x, r.y, r.w, r.h };
    }

    // Swapped, a screen is in the other one's place: layout_screens().
    nudge_t &screen(int item)
    {
        return (item == TOP_SCREEN) != (app_settings()->swap_screens != 0) ? layout_.top : layout_.bottom;
    }
    ControlLayout::Place &control(int item) { return layout_.controls[static_cast<size_t>(item - FIRST_CONTROL)]; }
    float &scale(int item) { return item < FIRST_CONTROL ? screen(item).scale : control(item).scale; }

    void show_screens()
    {
        moved_ = true;
        app_preview_layout(&layout_.top, &layout_.bottom);
    }

    // in pixels
    void move(int item, float x, float y)
    {
        if (item == NONE || width_ <= 0 || height_ <= 0)
            return;
        if (item < FIRST_CONTROL) {
            screen(item).x += x / width_;
            screen(item).y += y / height_;
            show_screens();
        } else {
            control(item).x += x / dp(1);
            control(item).y += y / dp(1);
        }
    }

    float least(int item) const { return item < FIRST_CONTROL ? SCREEN_LEAST : CONTROL_LEAST; }
    // Thimsy makes a screen larger than the app's slider does. It must not jump
    // to the end of the slider when it is made a little smaller.
    float most(int item) { return std::max(item < FIRST_CONTROL ? SCREEN_MOST : CONTROL_MOST, scale(item)); }

    void set_scale(float value)
    {
        if (selected_ == NONE)
            return;
        value = std::round(std::clamp(value, least(selected_), most(selected_)) * 100) / 100;
        if (value == scale(selected_))
            return;
        scale(selected_) = value;
        if (selected_ < FIRST_CONTROL)
            show_screens();
    }

    void size_step(int direction)
    {
        if (selected_ != NONE)
            set_scale(scale(selected_) + static_cast<float>(direction) * SIZE_STEP);
    }

    void step(int code, int x, int y)
    {
        steps_ = direction_ == code ? steps_ + 1 : 0;
        direction_ = code;
        if (selected_ == NONE) {
            select_next(1);
            return;
        }
        const float far = dp(steps_ >= FAST_AFTER ? FAST_STEP_DP : STEP_DP);
        move(selected_, static_cast<float>(x) * far, static_cast<float>(y) * far);
    }

    void select_next(int direction)
    {
        constexpr int ITEMS = FIRST_CONTROL + CONTROL_GROUPS;
        int item = selected_ == NONE ? direction > 0 ? -1 : ITEMS : selected_;
        for (int i = 0; i < ITEMS; i++) {
            item = (item + direction + ITEMS) % ITEMS;
            if (there(item)) {
                selected_ = item;
                size_key_ = 0;
                return;
            }
        }
    }

    void run(Action action)
    {
        switch (action) {
        case NOTHING:
            break;
        case SAVE:
            if (!layout_.save(app_prefs_folder(), app_settings()->layout)) {
                ui_message(trf(STR_state_could_not_save_to, app_prefs_folder()));
                break;
            }
            moved_ = false;
            app_layout_changed();
            ui_close_all(); // the app opens the editor from the game, too
            break;
        case RESET:
            size_key_ = 0; // its end goes to the dialog
            ui_confirm(tr(STR_menu_edit_controls), "", tr(STR_common_reset), true, [this] {
                if (!layout_.reset(app_prefs_folder()))
                    ui_message(trf(STR_state_could_not_save_to, app_prefs_folder()));
                moved_ = false;
                bar_x_ = bar_y_ = 0;
                selected_ = app_has_touch() ? NONE : TOP_SCREEN;
                app_layout_changed();
            });
            break;
        case CANCEL:
            ui_close_all(); // the destructor puts the screens back
            break;
        case HIDE:
            if (selected_ >= FIRST_CONTROL) {
                const char *id = control_ids[selected_ - FIRST_CONTROL];
                if (layout_.hidden.erase(id) == 0)
                    layout_.hidden.insert(id);
            }
            break;
        }
    }

    // --- places ---

    static const char *name_of(int button)
    {
        return tr(button == 0 ? STR_common_save : button == 1 ? STR_common_reset : STR_common_cancel);
    }

    static const char *key_of(int button)
    {
        return tr(button == 0 ? STR_button_a : button == 1 ? STR_common_start : STR_button_b);
    }

    void place()
    {
        if (app_has_touch())
            controls_.place(*app_settings(), layout_, width_, height_, true, true);
        if (selected_ != NONE && !there(selected_))
            selected_ = NONE;

        float wide = dp(PANEL_PAD * 2 + HANDLE), buttons[3];
        for (int i = 0; i < 3; i++) {
            buttons[i] = dp(BUTTON_PAD * 2 + 5) + glyph_width(key_of(i)) + text_width(name_of(i), 13, Face::BOLD);
            wide += buttons[i] + dp(MARGIN * 2);
        }
        const float tall = dp(BUTTON_H + 10);
        // The whole panel stays on the display, or it could not be dragged back.
        const float x = std::clamp((width_ - wide) / 2 + bar_x_, 0.0f, std::max(width_ - wide, 0.0f));
        const float lowest = std::max(height_ - tall - dp(SIZE_H + 6), 0.0f);
        float y = std::clamp(dp(TOP) + bar_y_, 0.0f, lowest);
        // A pad cannot drag it off what is being moved, so it makes room itself.
        if (with_pad_ && bar_x_ == 0 && bar_y_ == 0 && selected_ != NONE) {
            const Area a = area(selected_);
            const auto covered = [&](float top) {
                return std::min(a.y + a.h, top + height_ - lowest) - std::max(a.y, top);
            };
            if (covered(y) > 0 && covered(lowest) < covered(y))
                y = lowest;
        }
        bar_ = { x, y, wide, tall };
        handle_ = { x, y, dp(PANEL_PAD + HANDLE), tall };
        float at = x + dp(PANEL_PAD + HANDLE);
        for (int i = 0; i < 3; i++) {
            buttons_[i] = { at + dp(MARGIN), y + dp(5), buttons[i], dp(BUTTON_H) };
            at += buttons[i] + dp(MARGIN * 2);
        }
        size_ = { std::clamp(x + (wide - dp(SIZE_W)) / 2, 0.0f, std::max(width_ - dp(SIZE_W), 0.0f)), y + tall + dp(6),
                  dp(SIZE_W), dp(SIZE_H) };
        const float below = size_.y + dp(36), key = std::max(glyph_width(tr(STR_button_x)), glyph_width(tr(STR_button_y)));
        const float ends = selected_ >= FIRST_CONTROL ? dp(EYE + 8) + glyph_width(tr(STR_common_select)) : 0;
        slider_ = { size_.x + dp(SIZE_PAD + 14) + key, below, dp(SIZE_W - SIZE_PAD * 2 - 28) - key * 2 - ends, dp(EYE) };
        eye_ = { size_.x + size_.w - dp(SIZE_PAD) - ends + dp(8), below, ends - dp(8), dp(EYE) };
    }

    // --- touches ---

    // The upper one of what is at this point.
    int item_at(float x, float y) const
    {
        for (int item = FIRST_CONTROL + CONTROL_GROUPS - 1; item >= 0; item--)
            if (there(item) && area(item).has(x, y))
                return item;
        return NONE;
    }

    bool tap(const Area &a) const { return a.w > 0 && tapped(a.x, a.y, a.w, a.h); }

    void slide(float x)
    {
        const float part = std::clamp((x - slider_.x) / slider_.w, 0.0f, 1.0f);
        set_scale(least(selected_) + part * (most(selected_) - least(selected_)));
    }

    Action touch()
    {
        const Pointer &p = pointer();
        if (p.down && grab_ == FREE) {
            last_x_ = p.start_x;
            last_y_ = p.start_y;
            item_ = item_at(p.start_x, p.start_y);
            if (selected_ != NONE && slider_.has(p.start_x, p.start_y))
                grab_ = SIZE;
            else if (handle_.has(p.start_x, p.start_y))
                grab_ = BAR;
            else if (bar_.has(p.start_x, p.start_y) || (selected_ != NONE && size_.has(p.start_x, p.start_y)))
                grab_ = EMPTY;
            else {
                grab_ = item_ == NONE ? EMPTY : ITEM;
                with_pad_ = false; // the toolbar must not go away under a finger
            }
        }
        if (grab_ != FREE && (p.down || p.dragging)) {
            if (grab_ == SIZE)
                slide(p.x);
            if (p.dragging && grab_ == ITEM) {
                selected_ = item_;
                move(item_, p.x - last_x_, p.y - last_y_);
            }
            if (p.dragging && grab_ == BAR) {
                // from where it is, not from where the edge of the display held it
                bar_x_ = bar_.x + p.x - last_x_ - (width_ - bar_.w) / 2;
                bar_y_ = bar_.y + p.y - last_y_ - dp(TOP);
            }
            if (p.dragging || grab_ == SIZE) {
                last_x_ = p.x;
                last_y_ = p.y;
            }
        }
        if (!p.down)
            grab_ = FREE;

        static constexpr Action actions[3] = { SAVE, RESET, CANCEL };
        for (int i = 0; i < 3; i++)
            if (tap(buttons_[i]))
                return actions[i];
        if (selected_ != NONE) {
            if (selected_ >= FIRST_CONTROL && tap(eye_))
                return HIDE;
            if (tap(slider_)) {
                slide(p.x);
                return NOTHING;
            }
            if (tap(size_))
                return NOTHING;
        }
        if (!tap(bar_) && tapped(0, 0, width_, height_)) {
            selected_ = item_at(p.start_x, p.start_y);
            with_pad_ = false; // no frame has seen the finger of a short tap
        }
        return NOTHING;
    }

    // --- drawing ---

    void draw_bar() const
    {
        panel(bar_);
        // Icons.Rounded.DragIndicator: two columns of three dots
        const float x = handle_.x + dp(PANEL_PAD + HANDLE / 2), middle = bar_.y + bar_.h / 2;
        for (float column : { -2.4f, 2.4f })
            for (float row : { -4.8f, 0.0f, 4.8f })
                ui_list()->AddCircleFilled(ImVec2(x + dp(column), middle + dp(row)), dp(1.6f), color::TEXT3);
        for (int i = 0; i < 3; i++) {
            const Area &a = buttons_[i];
            fill(a.x, a.y, a.w, a.h, i == 0 ? color::GREEN : color::SURFACE2, 12);
            const float text = a.x + dp(BUTTON_PAD) + draw_glyph(a.x + dp(BUTTON_PAD), a.y + a.h / 2, key_of(i)) + dp(5);
            draw_text(text, a.y + (a.h - line_height(13, Face::BOLD)) / 2, name_of(i), 13, color::TEXT, Face::BOLD);
        }
    }

    void draw_size()
    {
        panel(size_);
        const float left = size_.x + dp(SIZE_PAD), right = size_.x + size_.w - dp(SIZE_PAD);
        const float line = size_.y + dp(19);
        const bool is_control = selected_ >= FIRST_CONTROL;
        const std::string value = trf(STR_control_scale_format, static_cast<double>(scale(selected_)));
        const std::string label = upper(is_control ? control_ids[selected_ - FIRST_CONTROL]
                                        : tr(selected_ == TOP_SCREEN ? STR_common_top_screen : STR_common_bottom_screen));
        float x = left + draw_glyph(left, line, tr(STR_button_l)) + dp(6);
        const float room = right - x - dp(6 + 12) - glyph_width(tr(STR_button_r)) - text_width(value, 11, Face::BOLD);
        x += draw_text(x, line - line_height(9.5f, Face::BOLD) / 2, label, 9.5f, color::EXTERNAL_EDIT, Face::BOLD, room)
            + dp(6);
        draw_glyph(x, line, tr(STR_button_r));
        draw_text(right - text_width(value, 11, Face::BOLD), line - line_height(11, Face::BOLD) / 2, value, 11,
                  color::TEXT, Face::BOLD);

        const float middle = slider_.y + slider_.h / 2;
        const float low = least(selected_), high = most(selected_);
        const float knob = slider_.x + slider_.w * std::clamp((scale(selected_) - low) / (high - low), 0.0f, 1.0f);
        draw_glyph(left, middle, tr(STR_button_x));
        fill(slider_.x, middle - dp(2), slider_.w, dp(4), color::SWITCH_OFF, 2);
        fill(slider_.x, middle - dp(2), knob - slider_.x, dp(4), color::GREEN, 2);
        ui_list()->AddCircleFilled(ImVec2(knob, middle), dp(8), color::GREEN);
        draw_glyph(slider_.x + slider_.w + dp(14), middle, tr(STR_button_y));
        if (!is_control)
            return;
        const bool hidden = layout_.hidden.count(control_ids[selected_ - FIRST_CONTROL]) != 0;
        const float eye = eye_.x + eye_.w - dp(EYE);
        draw_glyph(eye_.x, middle, tr(STR_common_select));
        if (hidden)
            fill(eye, eye_.y, dp(EYE), dp(EYE), color::RED_GLOW, 10);
        draw_icon(hidden ? Icon::SHOW : Icon::HIDE, eye + dp(8), eye_.y + dp(8), 18, hidden ? color::RED : color::TEXT2);
    }
};

}

ScreenPtr make_edit_controls_screen() { return std::make_unique<EditControls>(); }
