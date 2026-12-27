// Which key of the pad is which key of the DS: KeyMapperScreen of the app.
#include <algorithm>

#include "app_api.h"
#include "model/keymap.h"
#include "screens.h"

namespace {

constexpr int FUNCTIONS = SPECIAL_KEYS - 1, NAME_UNITS = 60;
constexpr Uint32 WAIT_MS = 10000;

// by the number of the DS key, KeyMap.buttons
const string_id_t key_labels[DS_KEYS] = {
    STR_keymap_up, STR_keymap_down, STR_common_left, STR_common_right, STR_button_a, STR_button_b, STR_button_x,
    STR_button_y, STR_button_l, STR_button_r, STR_common_start_2, STR_common_select_2,
};
const string_id_t function_labels[FUNCTIONS] = {
    STR_common_fast_forward, STR_common_quick_save, STR_common_quick_load, STR_common_swap_screens,
    STR_common_swap_layouts_1_2, STR_keymap_show_hide_buttons, STR_common_microphone_noise, STR_common_cycle_layouts,
    STR_common_turbo_rapid_fire, STR_linux_touch_pointer,
};

// Waits for one key, whatever it is: also the one that goes back. A pad has
// none left for Cancel, so it gives up after a while.
class CaptureScreen : public Screen {
public:
    CaptureScreen(std::string label, std::function<void(int)> on_key)
        : label_(std::move(label)), on_key_(std::move(on_key)), until_(SDL_GetTicks() + WAIT_MS) { }

    bool captures() const override { return true; }
    bool is_dialog() const override { return true; }

    int next_ms() override
    {
        const int left = this->left();
        return left <= 0 || seconds(left) != drawn_ ? 0 : (left - 1) % 1000 + 1;
    }

    void draw(float width, float height) override
    {
        const int left_ms = left();
        if (left_ms <= 0) {
            ui_pop(this);
            return;
        }
        drawn_ = seconds(left_ms);
        const float w = std::min(dp(300), width - dp(16)), room = w - dp(40);
        const std::string text = trf(STR_keymap_press_the_physical_button_for, label_);
        const float title = line_height(18, Face::TITLE), body = draw_paragraph(0, 0, room, text, 13, 0);
        const float h = dp(22 + 56 + 14) + title + dp(8) + body + dp(12 + 38 + 14);
        const float x = (width - w) / 2, y = (height - h) / 2;
        fill(x, y, w, h, color::SURFACE, 24);
        outline(x, y, w, h, color::LINE, 1, 24);
        draw_badge(Symbol::KEYBOARD, x + (w - dp(56)) / 2, y + dp(22), 56, color::GREEN);
        float at = y + dp(22 + 56 + 14);
        draw_text_in(x + dp(20), at, room, title, tr(STR_keymap_press_a_key), 18, color::TEXT, Face::TITLE);
        at += title + dp(8);
        at += draw_paragraph(x + dp(20), at, room, text, 13, color::TEXT2, Face::TEXT, 0.5f) + dp(12);
        const std::string cancel = std::string(tr(STR_common_cancel)) + " (" + std::to_string(drawn_) + ")";
        draw_text_in(x + dp(20), at, room, dp(38), cancel, 13, color::GREEN, Face::BOLD);
        if (tapped(x + dp(20), at, room, dp(38)))
            ui_pop(this);
    }

    void key(int code, bool down) override
    {
        if (!down || code <= 0)
            return;
        const std::function<void(int)> on_key = std::move(on_key_);
        ui_pop(this);
        if (on_key)
            on_key(code);
    }

private:
    std::string label_;
    std::function<void(int)> on_key_;
    const Uint32 until_;
    int drawn_ = 0;

    static int seconds(int ms) { return (ms + 999) / 1000; }
    int left() const { return static_cast<int>(static_cast<Sint32>(until_ - SDL_GetTicks())); }
};

class KeyMapScreen : public Screen {
public:
    KeyMapScreen()
    {
        map_.load(app_prefs_folder());
        build();
        rows_.select(KEYS_FROM);
    }

    void draw(float width, float height) override
    {
        std::vector<Hint> hints = { { "", tr(STR_common_navigate) }, { tr(STR_button_a), tr(STR_keymap_map) },
                                    { tr(STR_button_y), tr(STR_common_clear) },
                                    { tr(STR_button_b), tr(STR_common_back) } };
        if (rows_.selected() < KEYS_FROM) {
            hints[1].text = tr(STR_common_change);
            hints.erase(hints.begin() + 2);
        }
        const Box place = scaffold(width, height, tr(STR_keymap_map_controller), tr(STR_keymap_physical_gamepad),
                                   fitting(hints, width), [this] { ui_pop(this); });
        touched_profile_ = touched_clear_ = -1;
        rows_.draw(centered(place, 680));
        // not from inside the rows, which this replaces
        if (touched_profile_ >= 0)
            choose_profile(touched_profile_);
        else if (touched_clear_ >= 0)
            clear(touched_clear_);
    }

    void key(int code, bool down) override
    {
        if (!down)
            return;
        if (code == KEY_Y || code == KEY_DELETE) {
            if (rows_.selected() >= KEYS_FROM)
                clear(rows_.selected() - KEYS_FROM);
        } else if (rows_.key(code) == MenuCursor::CANCEL) {
            ui_pop(this);
        }
    }

private:
    static constexpr int KEYS_FROM = 2; // behind the profile and its device
    KeyMap map_;
    RowList rows_;
    int touched_profile_ = -1, touched_clear_ = -1;

    void save()
    {
        if (map_.save()) {
            app_keymap_changed();
        } else {
            ui_message(trf(STR_state_could_not_save_to, app_prefs_folder()));
            map_.load(app_prefs_folder()); // what counts in the game
        }
        build();
        ui_redraw();
    }

    void choose_profile(int profile)
    {
        profile = (profile + KEYMAP_PROFILES) % KEYMAP_PROFILES;
        if (profile == map_.profile())
            return;
        map_.set_profile(profile);
        save();
    }

    // The DS keys in the app's order, then the functions.
    void clear(int number)
    {
        if (number < DS_KEYS)
            map_.clear_key(keymap_order[number]);
        else
            map_.clear_special(number - DS_KEYS + 1);
        save();
    }

    void capture(int number)
    {
        const string_id_t label = number < DS_KEYS ? key_labels[keymap_order[number]] : function_labels[number - DS_KEYS];
        ui_push(std::make_unique<CaptureScreen>(tr(label), [this, number](int code) {
            if (number < DS_KEYS)
                map_.set_key(keymap_order[number], code);
            else
                map_.set_special(number - DS_KEYS + 1, code);
            save();
        }));
    }

    void draw_profiles(const Box &box, bool selected)
    {
        const float gap = dp(8), w = (box.w - gap * 2) / 3;
        for (int i = 0; i < KEYMAP_PROFILES; i++) {
            const float x = box.x + (w + gap) * static_cast<float>(i);
            const bool active = i == map_.profile();
            fill(x, box.y, w, box.h, active ? color::GREEN_DIM : color::SURFACE, 10);
            outline(x, box.y, w, box.h, active && selected ? color::RED : active ? color::GREEN : color::LINE,
                    active && selected ? 2 : 1, 10);
            draw_text_in(x + dp(6), box.y, w - dp(12), box.h, trf(STR_keymap_profile_2, i + 1), 12.5f,
                         active ? color::TEXT : color::TEXT2, active ? Face::BOLD : Face::TEXT);
            if (tapped(x, box.y, w, box.h))
                touched_profile_ = i;
        }
    }

    void draw_key(const Box &box, bool selected, int number, const std::string &title, const std::string &key)
    {
        fill(box.x, box.y, box.w, box.h, selected ? color::SURFACE2 : color::SURFACE, 16);
        if (selected)
            outline(box.x, box.y, box.w, box.h, color::RED, 2, 16);
        draw_badge(Symbol::GAMEPAD, box.x + dp(12), box.y + (box.h - dp(36)) / 2, 36, color::GREEN);
        const std::string map = tr(STR_keymap_map), clear = tr(STR_common_clear);
        const float clear_w = text_width(clear, 12, Face::BOLD) + dp(20), map_w = text_width(map, 12, Face::BOLD) + dp(20);
        const float clear_x = box.x + box.w - dp(6) - clear_w, map_x = clear_x - map_w;
        draw_text_in(map_x, box.y, map_w, box.h, map, 12, color::GREEN, Face::BOLD);
        draw_text_in(clear_x, box.y, clear_w, box.h, clear, 12, color::RED, Face::BOLD);
        const float x = box.x + dp(12 + 36 + 12), room = map_x - dp(4) - x;
        const float high = line_height(14) + dp(1) + line_height(11.5f), y = box.y + (box.h - high) / 2;
        draw_text(x, y, title, 14, color::TEXT, Face::TEXT, room, 0.8f);
        draw_text(x, y + line_height(14) + dp(1), key, 11.5f, color::TEXT2, Face::TEXT, room, 0.8f);
        if (tapped(clear_x, box.y, clear_w + dp(6), box.h))
            touched_clear_ = number;
    }

    void add_key(int number, const std::string &title, const std::string &key)
    {
        rows_.custom(56, [this, number, title, key](const Box &box, bool selected) {
            draw_key(box, selected, number, title, key);
        }, [this, number] { capture(number); });
    }

    void build()
    {
        rows_.clear();
        rows_.header(tr(STR_keymap_mapping_profile));
        rows_.custom(34, [this](const Box &box, bool selected) { draw_profiles(box, selected); },
                     [this] { choose_profile(map_.profile() + 1); },
                     [this](int direction) { choose_profile(map_.profile() + direction); });
        rows_.header(tr(STR_keymap_device));
        const std::string device = map_.device(map_.profile());
        rows_.nav(tr(STR_keymap_profile_device), device.empty() ? tr(STR_keymap_unnamed) : device,
                  [this, device] {
                      ui_enter_text(tr(STR_keymap_name_device), device, NAME_UNITS, false, [this](const std::string &name) {
                          map_.set_device(map_.profile(), name);
                          save();
                      });
                  },
                  tr(STR_common_name));

        rows_.header(tr(STR_keymap_ds_buttons));
        for (int i = 0; i < DS_KEYS; i++) {
            const std::string name = key_code_name(map_.key(keymap_order[i]));
            add_key(i, trf(STR_keymap_ds_button, tr(key_labels[keymap_order[i]])),
                    name.empty() ? tr(STR_keymap_unassigned) : name);
        }
        rows_.header(tr(STR_keymap_emulator_functions));
        for (int i = 0; i < FUNCTIONS; i++) {
            const std::string name = key_code_name(map_.special(i + 1));
            add_key(DS_KEYS + i, tr(function_labels[i]), name.empty() ? tr(STR_keymap_unassigned_2) : name);
        }
    }
};

}

ScreenPtr make_key_map_screen() { return std::make_unique<KeyMapScreen>(); }
