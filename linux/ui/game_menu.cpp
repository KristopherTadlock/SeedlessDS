// The menu over the paused game: GameMenu of the app's EmulatorScreen.kt.
#include <algorithm>
#include <cstdio>
#include <cstring>

#include "app_api.h"
#include "internal.h"
#include "parts.h"
#include "play.h"
#include "ra.h"

namespace {

int last_selected; // as in the app, for as long as the program runs

struct Option {
    Icon icon;
    std::string text;
    std::function<void()> run;
    bool highlighted = false, danger = false, active = false;
    std::string more = "";
};

// Not for an archive, where it takes as long as unpacking the game, and not for
// a homebrew game without an icon, whose header would be shown as one.
bool has_icon(const char *path)
{
    std::string end = path;
    end = end.substr(end.rfind('.') + 1);
    std::transform(end.begin(), end.end(), end.begin(), [](char c) { return static_cast<char>(c | 0x20); });
    if (end != "nds" && end != "dsi" && end != "srl")
        return false;
    unsigned char place[4] = {};
    std::FILE *file = std::fopen(path, "rb");
    if (file == nullptr)
        return false;
    bool good = std::fseek(file, 0x68, SEEK_SET) == 0 && std::fread(place, 1, 4, file) == 4;
    std::fclose(file);
    return good && (place[0] | place[1] | place[2] | place[3]) != 0;
}

class GameMenu : public Screen {
public:
    GameMenu()
    {
        cursor_.index = last_selected;
        load_picture();
    }

    ~GameMenu() override { texture_free(picture_); }

    void draw(float width, float height) override
    {
        const std::vector<Option> options = list();
        const bool per_game = app_has_per_game();
        fill(0, 0, width, height, color::OVER_GAME);
        draw_head(width, per_game);
        const float head = dp(64) + std::max(dp(1), 1.0f);
        const float foot = draw_hints(width, height, { { "", tr(STR_common_navigate) },
                                                      { tr(STR_button_a), tr(STR_common_accept) },
                                                      { tr(STR_button_b), tr(STR_menu_resume) } });

        // The app has 3 columns on a display that is wider than high, which is
        // a phone's 640 dp and more. A 4:3 display has 480 dp: 2 fit there.
        columns_ = width <= height ? 1 : width < dp(560) ? 2 : 3;
        cursor_.set_items(static_cast<int>(options.size()), columns_);
        last_selected = cursor_.index;

        const float side = dp(18), gap_x = dp(10), gap_y = dp(6), tall = dp(42), pad = dp(14);
        const float room = height - head - foot;
        const float wide = (width - side * 2 - gap_x * static_cast<float>(columns_ - 1)) / static_cast<float>(columns_);
        const int rows = (static_cast<int>(options.size()) + columns_ - 1) / columns_;
        const float content = pad * 2 + static_cast<float>(rows) * (tall + gap_y) - gap_y;
        if (follow_) {
            const int row = cursor_.index / columns_;
            const float at = pad + static_cast<float>(row) * (tall + gap_y);
            scroll_.show(row == 0 ? 0 : at - gap_y, row == rows - 1 ? content : at + tall + gap_y);
            follow_ = false;
        }
        std::function<void()> run;
        scroll_.begin(0, head, width, room, content);
        for (size_t i = 0; i < options.size(); i++) {
            const int column = static_cast<int>(i) % columns_, row = static_cast<int>(i) / columns_;
            const float x = side + static_cast<float>(column) * (wide + gap_x);
            const float y = head + pad + static_cast<float>(row) * (tall + gap_y) - scroll_.offset;
            draw_tile(options[i], x, y, wide, tall, static_cast<int>(i) == cursor_.index);
            if (tapped(x, y, wide, tall)) {
                last_selected = cursor_.index = static_cast<int>(i);
                run = options[i].run;
            }
        }
        scroll_.end();
        if (run)
            run();
        else if (tapped(0, 0, width, height - foot))
            ui_close_all();
    }

    void key(int code, bool down) override
    {
        if (!down)
            return;
        if (code == KEY_GUIDE) { // what opened it closes it
            ui_close_all();
            return;
        }
        const std::vector<Option> options = list();
        cursor_.set_items(static_cast<int>(options.size()), columns_);
        switch (cursor_.key(code)) {
        case MenuCursor::MOVED:
            last_selected = cursor_.index;
            follow_ = true;
            break;
        case MenuCursor::ACCEPT:
            options[static_cast<size_t>(cursor_.index)].run();
            break;
        case MenuCursor::CANCEL:
            ui_close_all();
            break;
        default:
            break;
        }
    }

private:
    MenuCursor cursor_;
    Scroll scroll_;
    int columns_ = 3;
    bool follow_ = true;
    ImTextureID picture_ = ImTextureID_Invalid;

    // The game's own icon. The app shows a cover from its game list there.
    void load_picture()
    {
        uint32_t palette[16];
        uint8_t dots[32 * 32], names[256];
        if (!has_icon(app_rom()) || !nds_rom_icon(app_rom(), palette, dots, names))
            return;
        std::vector<uint8_t> pixels(32 * 32 * 4);
        bool seen = false;
        for (size_t i = 0; i < 32 * 32; i++) {
            const uint32_t c = palette[dots[i] & 15];
            const uint8_t rgba[4] = { static_cast<uint8_t>(c >> 16), static_cast<uint8_t>(c >> 8),
                                      static_cast<uint8_t>(c), static_cast<uint8_t>(c >> 24) };
            memcpy(&pixels[i * 4], rgba, 4);
            seen = seen || rgba[3] != 0;
        }
        if (seen)
            picture_ = texture_rgba(32, 32, pixels.data(), false);
    }

    static void open(ScreenPtr screen) { ui_push(std::move(screen)); }

    // The rows of the app in its order, and "Touch pointer" right behind the
    // first: a game may need it from its first screen on, and a pad gets there
    // with one step. "Show controls" is there only for a
    // touch screen. "Change layout" is there unless one screen is shown alone;
    // the app also hides it for the presets of a second display, which Linux
    // does not have.
    static std::vector<Option> list()
    {
        const settings_t *settings = app_settings();
        const bool per_game = app_has_per_game(), known = ra_game_title() != nullptr;
        std::vector<Option> out;
        auto add = [&](Icon icon, string_id_t text, std::function<void()> run) -> Option & {
            out.push_back({ icon, tr(text), std::move(run) });
            return out.back();
        };
        add(Icon::PLAY, STR_menu_resume, ui_close_all).highlighted = true;
        Option &pointer = add(Icon::POINTER, STR_linux_touch_pointer, [] { app_set_pen(!app_pen()); ui_close_all(); });
        pointer.active = app_pen() != 0;
        pointer.more = tr(pointer.active ? STR_linux_on : STR_linux_off);
        add(Icon::SETTINGS, STR_common_settings, [] { open(make_settings_screen(false)); });
        Option &game = add(Icon::TUNE, STR_common_game_settings, [] { open(make_settings_screen(true)); });
        game.active = per_game;
        game.more = tr(per_game ? STR_common_active_3 : STR_menu_global_2);
        add(Icon::SAVE, STR_common_save_state, [] { open(make_state_screen(false)); });
        add(Icon::FOLDER, STR_common_load_state, [] { open(make_state_screen(true)); });
        add(Icon::BOLT, STR_common_cheats, [] { open(make_cheats_screen()); });
        if (known)
            add(Icon::TROPHY, STR_common_achievements, [] { open(make_achievements_screen()); });
        if (known && ra_has_leaderboards())
            add(Icon::LEADERBOARD, STR_common_leaderboards, [] { open(make_leaderboards_screen()); });
        add(Icon::EDIT, STR_menu_edit_controls, [] { open(make_edit_controls_screen()); });
        if (app_has_touch()) {
            const bool shown = play_controls_shown();
            add(shown ? Icon::HIDE : Icon::SHOW, shown ? STR_menu_hide_controls : STR_menu_show_controls,
                [] { play_toggle_controls(); ui_close_all(); });
        }
        add(Icon::SWAP, STR_common_swap_screens, [] { app_shortcut(SPECIAL_SWAP_SCREENS, 0); ui_close_all(); });
        add(Icon::DASHBOARD, STR_common_dual_screen_presets, [] { open(make_presets_screen()); });
        // not while a second display would have the other screen
        if (!((settings->dual_screen_preset != 0 || settings->single_screen) && settings->external_display_type != 0))
            add(Icon::DASHBOARD, STR_menu_change_layout, [] { app_shortcut(SPECIAL_CYCLE_LAYOUTS, 0); ui_close_all(); });
        add(Icon::MOON, app_lid_closed() ? STR_menu_open_lid : STR_menu_close_lid,
            [] { app_set_lid(!app_lid_closed()); ui_close_all(); });
        add(Icon::HELP, STR_common_help, [] { open(make_help_screen()); });
        add(Icon::RESTART, STR_common_reset, [] {
            ui_confirm(tr(STR_menu_reset_the_game), tr(STR_menu_unsaved_progress_will_be_lost), tr(STR_common_reset), true,
                       [] { app_reset(); ui_close_all(); });
        }).danger = true;
        add(Icon::EXIT, STR_menu_exit, [] {
            ui_confirm(tr(STR_menu_exit_the_game), tr(STR_menu_the_emulator_will_close_and_unsaved_progress),
                       tr(STR_menu_exit), true, [] { app_exit(); });
        }).danger = true;
        return out;
    }

    void draw_head(float width, bool per_game) const
    {
        const float x = dp(18), y = dp(12), size = dp(40);
        const char *known = ra_game_title();
        const std::string title = known != nullptr ? known : app_game();
        fill(x, y, size, size, color::SURFACE2, 10);
        if (picture_ != ImTextureID_Invalid) {
            draw_image(picture_, x, y, size, size, 10);
        } else {
            size_t first = 1;
            while (first < title.size() && (title[first] & 0xc0) == 0x80)
                first++;
            draw_text_in(x, y, size, size, title.substr(0, first), 18, color::TEXT2, Face::TITLE);
        }

        float right = width - dp(18);
        int earned = 0, total = 0;
        if (ra_counts(&earned, &total) && total > 0) {
            const std::string counts = trf(STR_achievement_menu_progress, earned, total);
            right -= text_width(counts, 11);
            draw_text(right, y + (size - line_height(11)) / 2, counts, 11, color::TEXT2);
            right -= dp(16);
            draw_icon(Icon::TROPHY, right, y + (size - dp(16)) / 2, 16, color::GOLD);
        }
        const float text_x = x + size + dp(12), room = right - text_x - dp(8);
        const float lines = line_height(16, Face::TITLE) + line_height(9);
        float text_y = y + (size - lines) / 2;
        draw_text(text_x, text_y, title, 16, color::TEXT, Face::TITLE, room);
        text_y += line_height(16, Face::TITLE);
        const float used = draw_text(text_x, text_y, tr(STR_menu_paused), 9, color::RED, Face::BOLD);
        draw_text(text_x + used, text_y, tr(per_game ? STR_menu_per_game_settings : STR_menu_global_settings), 9,
                  color::TEXT3, Face::TEXT, room - used);
        fill(0, dp(64), width, std::max(dp(1), 1.0f), color::LINE);
    }

    static void draw_tile(const Option &option, float x, float y, float w, float h, bool selected)
    {
        const uint32_t strength = selected ? 0x2e : option.highlighted ? 0x1a : 0x0b; // 18, 10 and 4.5 %
        fill(x, y, w, h, color::argb(strength << 24 | 0xffffff), 10);
        if (option.highlighted)
            fill(x, y + (h - dp(24)) / 2, dp(3), dp(24), color::RED);
        if (selected)
            outline(x, y, w, h, color::RED, 2, 10);
        draw_icon(option.icon, x + dp(14), y + (h - dp(20)) / 2, 20, option.danger ? color::RED : color::TEXT2);
        float right = x + w - dp(12);
        if (!option.more.empty()) {
            const float wide = text_width(option.more, 8.5f, Face::BOLD);
            right -= wide;
            draw_text(right, y + (h - line_height(8.5f, Face::BOLD)) / 2, option.more, 8.5f,
                      option.active ? color::GREEN : color::TEXT3, Face::BOLD);
            right -= dp(6);
        }
        const float text_x = x + dp(14 + 20 + 12);
        draw_text_in(text_x, y, right - text_x, h, option.text, 13, option.danger ? color::RED : color::TEXT, Face::TEXT,
                     0);
    }
};

}

ScreenPtr make_game_menu() { return std::make_unique<GameMenu>(); }
