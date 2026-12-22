// The settings, global and of one game: SettingsScreen of the app. All changes
// are made in a copy, which counts and is written when the screen is left, as
// in the app. The rows of RetroAchievements are ra/'s and save at once.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

#include "app_api.h"
#include "model/settings.h"
#include "parts.h"
#include "screens.h"

namespace {

using Names = std::vector<std::string>;

Names names(std::initializer_list<string_id_t> ids)
{
    Names all;
    for (string_id_t id : ids)
        all.push_back(tr(id));
    return all;
}

struct Category {
    Picture picture;
    string_id_t title, text;
};
const Category categories[] = {
    { Symbol::FILM, STR_settings_video, STR_settings_frameskip_fast_forward_3d_render_fps },
    { Symbol::MONITOR, STR_settings_screens, STR_settings_layout_filter_rotation_external_display },
    { Symbol::DPAD, STR_settings_on_screen_controls, STR_settings_virtual_pad_opacity_special_buttons },
    { Symbol::GAMEPAD, STR_settings_physical_controller, STR_settings_button_mapping_rumble_sticks_triggers },
    { Symbol::SPEAKER, STR_settings_audio, STR_settings_volume_latency_microphone },
    { Symbol::CHIP, STR_settings_ds_system, STR_settings_firmware_nickname_language_color_rtc },
    { Icon::SAVE, STR_settings_saves_and_states, STR_settings_autosave_autoload_confirmations },
    { Icon::TUNE, STR_settings_advanced, STR_settings_performance_cheats_bios_data },
    { Icon::TROPHY, STR_common_retroachievements_2, STR_settings_login_achievements_notifications_encore },
    { Symbol::PAPER, STR_settings_licenses, STR_settings_licenses_summary },
};
enum { VIDEO, SCREENS, CONTROLS, PAD, AUDIO, SYSTEM, SAVES, ADVANCED, ACHIEVEMENTS, LICENSES, CATEGORIES };
static_assert(sizeof categories / sizeof *categories == CATEGORIES);

// SettingsRepo.irScales by size: the place in this list is what is chosen, the
// number is what the file has. settings_scale() knows how large each is.
const int resolutions[] = { 0, 1, 4, 2, 5, 6, 7, 3 };
const int fast_forward_speeds[] = { 0, 1, 2, 3, 4, 6, 7, 8, 9, 10, 11, 12, 5 };
const char *const filters[] = { "None", "Linear", "Scale2X", "HQ2X", "Quilez", "Scanline", "FXAA", "FXAA HQ", "SMAA",
                                "sharp_bilinear", "sharp_bilinear+nds_color", "lcd1x", "lcd1x+nds_color", "zfast_lcd",
                                "zfast_lcd+nds_color" };
constexpr int CUSTOM_FOLDER = 2;
constexpr float MAX_WIDTH = 680;

template <size_t COUNT>
int place_of(const int (&list)[COUNT], int value)
{
    const auto *found = std::find(std::begin(list), std::end(list), value);
    return found == std::end(list) ? 0 : static_cast<int>(found - list);
}

int days_of(int month) { return month == 2 ? 29 : month == 4 || month == 6 || month == 9 || month == 11 ? 30 : 31; }
int days_of(int month, int year)
{
    const bool leap = year % 4 == 0 && (year % 100 != 0 || year % 400 == 0);
    return month == 2 && !leap ? 28 : days_of(month);
}

// SeekBar's whole per cent. The app cuts the rest off, so that 0.29 is 28 there
// and one more step gives 0.29 again.
int percent(float value) { return static_cast<int>(std::lround(value * 100)); }

class SettingsScreen : public Screen {
public:
    explicit SettingsScreen(bool per_game)
        : per_game_(per_game), first_(per_game ? *app_settings() : *app_global_settings()), now_(first_) { }

    // The program may end while the screen is open.
    ~SettingsScreen() override { save(); }

    void draw(float width, float height) override
    {
        if (category_ < 0)
            draw_home(width, height);
        else
            draw_category(width, height);
    }

    void key(int code, bool down) override
    {
        if (!down)
            return;
        if (category_ < 0) {
            home_key(code);
        } else if (rows_.key(code) == MenuCursor::CANCEL) {
            back();
        }
    }

private:
    const bool per_game_;
    settings_t first_, now_;    // as the file has them, and with the changes
    int category_ = -1;
    bool presets_ = false;      // the page inside SCREENS
    int presets_row_ = 0;
    RowList rows_;

    MenuCursor home_;
    Scroll home_scroll_;
    int columns_ = 1;
    bool on_reset_ = false, follow_ = true;

    // --- saving and leaving ---

    void save()
    {
        if (settings_equal(first_, now_))
            return;
        say(app_save_settings(per_game_, &now_));
        first_ = now_;
    }

    // What could not be written counts until the program ends.
    static void say(int result)
    {
        if (result != 0)
            ui_message(trf(STR_state_could_not_save_to, app_prefs_folder()));
    }

    void back()
    {
        if (presets_) {
            presets_ = false;
            build();
            rows_.select(presets_row_);
        } else if (category_ >= 0) {
            category_ = -1;
            follow_ = true;
        } else {
            save();
            ui_pop(this);
            return;
        }
        ui_redraw();
    }

    // Another screen over this one: what was changed so far counts there.
    void open(ScreenPtr screen)
    {
        save();
        ui_push(std::move(screen));
    }

    void open_category(int number)
    {
        home_.index = number;
        on_reset_ = false;
        if (number == LICENSES) {
            ui_push(make_licenses_screen());
            return;
        }
        category_ = number;
        presets_ = false;
        rows_ = RowList();
        build();
        ui_redraw();
    }

    void ask_reset()
    {
        ui_confirm(tr(STR_settings_reset_to_global_settings), tr(STR_settings_this_discards_this_game_s_own_settings_and),
                   tr(STR_common_reset), true, [this] {
                       now_ = first_; // what was changed here goes too
                       say(app_clear_per_game());
                       ui_pop(this);
                   });
    }

    // --- the ten categories ---

    void home_key(int code)
    {
        home_.set_items(CATEGORIES, columns_);
        follow_ = true;
        if (on_reset_) {
            if (code == KEY_DOWN || code == KEY_RIGHT)
                on_reset_ = false;
            else if (key_is_accept(code))
                ask_reset();
            else if (key_is_cancel(code))
                back();
            return;
        }
        if (per_game_ && (code == KEY_UP ? home_.index < columns_ : code == KEY_LEFT && home_.index == 0)) {
            on_reset_ = true;
            return;
        }
        switch (home_.key(code)) {
        case MenuCursor::ACCEPT: open_category(home_.index); break;
        case MenuCursor::CANCEL: back(); break;
        default: break;
        }
    }

    static float card_height(const Category &category, float w)
    {
        const float room = w - dp(14 * 2 + 38 + 13 + 19 + 4);
        const float text = line_height(14.5f, Face::TITLE) + draw_paragraph(0, 0, room, tr(category.text), 11.5f, 0);
        return std::max(text, dp(38)) + dp(13 * 2);
    }

    void draw_card(int number, const Box &box) const
    {
        const Category &category = categories[number];
        const bool selected = !on_reset_ && home_.index == number;
        fill(box.x, box.y, box.w, box.h, color::SURFACE, 15);
        outline(box.x, box.y, box.w, box.h, selected ? color::RED : color::LINE, selected ? 2 : 1, 15);
        draw_badge(category.picture, box.x + dp(14), box.y + (box.h - dp(38)) / 2, 38,
                   number % 2 == 0 ? color::GREEN : color::RED);
        const float x = box.x + dp(14 + 38 + 13), room = box.w - dp(14 * 2 + 38 + 13 + 19 + 4);
        const float text = line_height(14.5f, Face::TITLE) + draw_paragraph(0, 0, room, tr(category.text), 11.5f, 0);
        const float y = box.y + (box.h - text) / 2;
        draw_text(x, y, tr(category.title), 14.5f, color::TEXT, Face::TITLE, room, 0.8f);
        draw_paragraph(x, y + line_height(14.5f, Face::TITLE), room, tr(category.text), 11.5f, color::TEXT3);
        draw_icon(Icon::CHEVRON, box.x + box.w - dp(14 + 19), box.y + (box.h - dp(19)) / 2, 19, color::TEXT3);
    }

    void draw_banner(const Box &box, const std::string &subtitle) const
    {
        const ImU32 accent = per_game_ ? color::GREEN : color::TEXT3;
        fill(box.x, box.y, box.w, box.h, per_game_ ? color::GREEN_DIM : color::SURFACE, 12);
        ui_list()->AddCircleFilled(ImVec2(box.x + dp(14 + 3.5f), box.y + box.h / 2), dp(3.5f), accent);
        const float y = box.y + (box.h - line_height(9.5f)) / 2;
        float x = box.x + dp(14 + 7 + 9);
        x += draw_text(x, y, tr(per_game_ ? STR_settings_per_game_settings : STR_settings_global_settings), 9.5f, accent,
                       Face::BOLD);
        const float room = box.x + box.w - dp(14) - x;
        if (per_game_ && room > dp(20))
            draw_text(x, y, trf(STR_detail_suffix, subtitle), 9.5f, color::TEXT3, Face::TEXT, room);
    }

    void draw_home(float width, float height)
    {
        const std::string subtitle = !per_game_ ? tr(STR_settings_global)
            : trf(STR_common_only_for, app_game(), tr(app_has_per_game() ? STR_common_active_2 : STR_menu_global));
        const std::vector<Hint> hints = { { "", tr(STR_common_navigate) }, { tr(STR_button_a), tr(STR_common_open) },
                                          { tr(STR_button_b), tr(STR_common_back) } };
        const Box all = scaffold(width, height, tr(STR_common_settings), subtitle, hints, [this] { back(); });
        const Box place = centered(all, MAX_WIDTH);
        const float x = place.x + dp(16), w = place.w - dp(32), gap = dp(8);
        columns_ = width >= dp(600) ? 2 : 1;
        home_.set_items(CATEGORIES, columns_);

        const float banner = dp(14), banner_h = line_height(9.5f) + dp(20);
        const float reset = banner + banner_h + dp(10), reset_h = per_game_ ? dp(43) : 0;
        float y = per_game_ ? reset + reset_h : banner + banner_h;
        const float card_w = (w - gap * static_cast<float>(columns_ - 1)) / static_cast<float>(columns_);
        Box cards[CATEGORIES];
        for (int first = 0; first < CATEGORIES; first += columns_) {
            const int end = std::min(first + columns_, static_cast<int>(CATEGORIES));
            float h = 0;
            for (int i = first; i < end; i++)
                h = std::max(h, card_height(categories[i], card_w));
            y += gap;
            for (int i = first; i < end; i++)
                cards[i] = { x + (card_w + gap) * static_cast<float>(i - first), y, card_w, h };
            y += h;
        }
        const float content = y + dp(24);
        if (follow_) {
            const Box &card = cards[home_.index];
            if (on_reset_)
                home_scroll_.show(0, reset + reset_h);
            else
                home_scroll_.show(home_.index < columns_ ? 0 : card.y - gap,
                                  home_.index >= CATEGORIES - columns_ ? content : card.y + card.h + gap);
            follow_ = false;
        }

        int touched = -1;
        bool ask = false;
        home_scroll_.begin(place.x, place.y, place.w, place.h, content);
        const float down = place.y - home_scroll_.offset;
        draw_banner({ x, down + banner, w, banner_h }, subtitle);
        if (per_game_) {
            const float top = down + reset;
            fill(x, top, w, reset_h, faint(color::RED, 0.13f), 12);
            if (on_reset_)
                outline(x, top, w, reset_h, color::RED, 2, 12);
            draw_icon(Icon::RESTART, x + dp(14), top + (reset_h - dp(19)) / 2, 19, color::RED);
            draw_text_in(x + dp(43), top, w - dp(57), reset_h, tr(STR_settings_reset_to_global_settings_2), 13,
                         color::RED, Face::BOLD, 0);
            ask = tapped(x, top, w, reset_h);
        }
        for (int i = 0; i < CATEGORIES; i++) {
            Box box = cards[i];
            box.y += down;
            if (box.y + box.h < place.y || box.y > place.y + place.h)
                continue;
            draw_card(i, box);
            if (tapped(box.x, box.y, box.w, box.h))
                touched = i;
        }
        home_scroll_.end();
        if (ask)
            ask_reset();
        else if (touched >= 0)
            open_category(touched);
    }

    // --- one category ---

    void draw_category(float width, float height)
    {
        const Category &category = categories[category_];
        const std::vector<Hint> hints = { { "", tr(STR_common_navigate) }, { tr(STR_button_a), tr(STR_common_change) },
                                          { tr(STR_button_b), tr(STR_common_back) } };
        const Box place = scaffold(width, height, tr(category.title), tr(category.text), hints, [this] { back(); });
        if (category_ >= 0) // still, after a touch of the arrow
            rows_.draw(centered(place, MAX_WIDTH));
    }

    void build()
    {
        rows_.clear();
        switch (category_) {
        case VIDEO: video(); break;
        case SCREENS: presets_ ? preset_page() : screens(); break;
        case CONTROLS: controls(); break;
        case PAD: pad(); break;
        case AUDIO: audio(); break;
        case SYSTEM: system(); break;
        case SAVES: saves(); break;
        case ADVANCED: advanced(); break;
        case ACHIEVEMENTS:
            ra_settings_rows(rows_, [this] {
                if (category_ == ACHIEVEMENTS) {
                    build();
                    ui_redraw();
                }
            });
            break;
        default: break;
        }
    }

    void group(string_id_t title) { rows_.header(tr(title)); }

    void toggle(string_id_t title, string_id_t text, int settings_t::*field)
    {
        rows_.toggle(tr(title), tr(text), now_.*field != 0, [this, field](bool on) {
            now_.*field = on;
            build();
        });
    }

    void choice(string_id_t title, string_id_t text, const Names &options, int settings_t::*field)
    {
        rows_.choice(tr(title), tr(text), options, now_.*field, [this, field](int number) {
            now_.*field = number;
            build();
        });
    }

    void number(string_id_t title, string_id_t text, int settings_t::*field, int low, int high, int step = 1)
    {
        rows_.slider(tr(title), tr(text), now_.*field, low, high, step, "", [this, field](int value) {
            now_.*field = value;
            build();
        });
    }

    void part(string_id_t title, string_id_t text, float settings_t::*field)
    {
        rows_.slider(tr(title), tr(text), percent(now_.*field), 0, 100, 1, tr(STR_percent_unit), [this, field](int value) {
            now_.*field = static_cast<float>(value) / 100;
            build();
        });
    }

    // how much a zone is larger than the control: 1 to 3 as 0 to 100 %
    void zone(string_id_t title, string_id_t text, float settings_t::*field)
    {
        const int value = static_cast<int>(std::lround((now_.*field - 1) * 50));
        rows_.slider(tr(title), tr(text), value, 0, 100, 1, tr(STR_percent_unit), [this, field](int changed) {
            now_.*field = 1 + static_cast<float>(changed) / 50;
            build();
        });
    }

    void video()
    {
        group(STR_settings_performance);
        rows_.choice(tr(STR_settings_frameskip),
                     tr(now_.dynamic_resolution ? STR_settings_off_while_dynamic_3d_resolution_is_on_the_two_never_run_together
                                                : STR_settings_skips_frames_to_keep_up_to_speed_manual_uses),
                     names({ STR_common_none, STR_settings_manual, STR_settings_automatic }), now_.frameskip_type,
                     [this](int type) {
                         settings_set_frameskip(now_, type);
                         build();
                     });
        if (now_.dynamic_resolution)
            rows_.disable();
        number(STR_settings_frameskip_value, STR_settings_how_many_frames_to_skip_manual_mode_only,
               &settings_t::frameskip_value, 0, 9);
        toggle(STR_settings_safe_frameskip, STR_settings_avoids_skipping_frames_that_would_cause,
               &settings_t::frameskip_safe);
        const Names speeds = names({ STR_settings_0_5x, STR_settings_1_5x, STR_settings_2x, STR_settings_3x,
                                     STR_settings_4x, STR_settings_5x, STR_settings_6x, STR_settings_8x,
                                     STR_settings_10x, STR_settings_12x, STR_settings_16x, STR_settings_20x,
                                     STR_settings_unlimited });
        rows_.choice(tr(STR_settings_max_fast_forward_speed), tr(STR_settings_speed_cap_when_speeding_up_the_game), speeds,
                     place_of(fast_forward_speeds, now_.fast_forward_speed), [this](int place) {
                         now_.fast_forward_speed = fast_forward_speeds[place];
                         build();
                     });
        toggle(STR_settings_fast_forward_as_toggle, STR_settings_turns_on_off_with_a_tap_instead_of_holding,
               &settings_t::fast_forward_toggle);
        toggle(STR_settings_fast_forward_indicator, STR_settings_shows_an_icon_when_the_game_is_sped_up,
               &settings_t::show_fast_forward_indicator);

        group(STR_settings_3d_render);
        Names sizes;
        for (int number : resolutions) {
            settings_t other = now_;
            other.internal_resolution = number;
            const unsigned scale = settings_scale(&other);
            sizes.push_back(scale == 1 ? tr(STR_settings_1x_native) : std::to_string(scale) + tr(STR_settings_x));
        }
        // The app locks this one over a game and has its game list for it. Here
        // is no other place, and what is chosen counts from the next start on,
        // as the text says.
        rows_.choice(tr(STR_settings_internal_3d_resolution),
                     tr(STR_settings_renders_3d_above_native_sharper_but_heavier_applies_when_you_open_the_next), sizes,
                     place_of(resolutions, now_.internal_resolution), [this](int place) {
                         now_.internal_resolution = resolutions[place];
                         now_.hires_3d = now_.internal_resolution > 0;
                         build();
                     });
        const bool skips = now_.frameskip_type != 0;
        rows_.toggle(tr(STR_settings_dynamic_3d_resolution),
                     tr(skips ? STR_settings_off_while_frameskip_is_on_the_two_never_run_together
                              : STR_settings_drops_the_3d_resolution_one_step_when_the_game_falls_behind_and_raises_it_b),
                     now_.dynamic_resolution != 0, [this](bool on) {
                         settings_set_dynamic_resolution(now_, on);
                         build();
                     });
        if (skips)
            rows_.disable();
        toggle(STR_settings_multi_threaded_3d_render, STR_settings_spreads_3d_rasterizing_across_several_cores,
               &settings_t::threaded_3d);
        toggle(STR_settings_16_bit_render, STR_settings_uses_16_bit_color_in_3d_less_memory_slightly,
               &settings_t::textures_16bit);
        toggle(STR_settings_disable_edge_marking, STR_settings_removes_the_black_outline_the_ds_draws_around,
               &settings_t::disable_edge_marking);
        toggle(STR_settings_interframe_blending, STR_settings_blends_frames_to_smooth_the_flicker_of_some,
               &settings_t::blend);
        toggle(STR_settings_keep_main_screen_on_top, STR_settings_forces_the_game_s_main_screen_to_always_be,
               &settings_t::fix_main_screen);

        group(STR_settings_on_screen);
        toggle(STR_settings_show_fps, STR_settings_shows_the_speed_counter_on_screen, &settings_t::show_fps);
        toggle(STR_settings_show_3d_resolution,
               STR_settings_shows_the_3d_resolution_in_use_and_the_configured_one_next_to_the_fps_count,
               &settings_t::show_scale);
        toggle(STR_settings_fps_with_transparent_background,
               STR_settings_removes_the_dark_background_of_the_fps_counter, &settings_t::fps_transparent);
    }

    void screens()
    {
        const bool preset = now_.dual_screen_preset != 0;
        group(STR_common_dual_screen_presets);
        if (preset)
            rows_.custom(line_height(11.5f) / dp(1) + 2, [](const Box &box, bool) {
                draw_text(box.x + dp(4), box.y, tr(STR_settings_some_settings_are_hidden_the_preset_owns_them), 11.5f,
                          color::TEXT3, Face::TEXT, box.w - dp(8), 0.75f);
            }, nullptr);
        rows_.choice(tr(STR_common_preset), tr(STR_settings_which_ds_screen_stays_on_the_device_and_which),
                     names({ STR_presets_disabled_manual_layout, STR_presets_top_here_bottom_on_tv,
                             STR_presets_bottom_here_top_on_tv }),
                     now_.dual_screen_preset, [this](int number) {
                         settings_set_preset(now_, number);
                         build();
                     });
        rows_.nav(tr(STR_settings_dualscreen_presets_config),
                  tr(STR_settings_scaling_fill_area_and_vertical_alignment_for), [this] {
                      presets_row_ = rows_.selected();
                      presets_ = true;
                      rows_ = RowList();
                      build();
                  });

        group(STR_settings_layout);
        const Names layouts = names({ STR_settings_landscape_1_1, STR_settings_landscape_x_1, STR_settings_vertical,
                                      STR_common_integer_scale, STR_settings_fullscreen });
        if (!preset) {
            choice(STR_settings_screen_layout, STR_settings_how_the_ds_s_two_screens_are_arranged, layouts,
                   &settings_t::layout);
            choice(STR_settings_second_layout, STR_settings_alternate_layout_for_the_special_button_swap, layouts,
                   &settings_t::layout2);
        }
        choice(STR_settings_rotation, STR_settings_orientation_of_the_device_screen,
               names({ STR_settings_automatic, STR_settings_landscape, STR_settings_landscape_flipped,
                       STR_settings_portrait, STR_settings_portrait_flipped }),
               &settings_t::rotation_mode);
        int filter = 0;
        for (size_t i = 0; i < std::size(filters); i++)
            if (strcmp(filters[i], now_.filter) == 0)
                filter = static_cast<int>(i);
        rows_.choice(tr(STR_settings_image_filter), tr(STR_settings_image_smoothing_scaling_shader),
                     names({ STR_common_none, STR_settings_linear, STR_settings_scale2x, STR_settings_hq2x,
                             STR_settings_quilez, STR_settings_scanline, STR_settings_fxaa, STR_settings_fxaa_hq,
                             STR_settings_smaa, STR_settings_sharp_bilinear, STR_settings_sharp_bilinear_nds_color,
                             STR_settings_lcd1x, STR_settings_lcd1x_nds_color, STR_settings_zfast_lcd,
                             STR_settings_zfast_lcd_nds_color }),
                     filter, [this](int number) {
                         snprintf(now_.filter, sizeof now_.filter, "%s", filters[number]);
                         build();
                     });
        toggle(STR_common_swap_screens, STR_settings_puts_the_bottom_screen_on_top_and_vice_versa,
               &settings_t::swap_screens);
        if (!preset) {
            rows_.choice(tr(STR_settings_single_screen), tr(STR_settings_show_only_one_of_the_ds_screens_touch_works),
                         names({ STR_settings_off, STR_settings_top_only, STR_settings_bottom_only }),
                         !now_.single_screen ? 0 : now_.single_bottom ? 2 : 1, [this](int number) {
                             now_.single_screen = number != 0;
                             now_.single_bottom = number == 2;
                             build();
                         });
            toggle(STR_common_integer_scale, STR_settings_scales_both_screens_by_a_whole_number_so_a_ds,
                   &settings_t::integer_scale);
        }
        // The app's rows for an external display are not here: there is none.
    }

    // PRESETS_PAGE, without the rows for the external display. It is not
    // play/'s screen of the game menu, because that one changes the settings
    // in use at once, and this page may belong to the others.
    void preset_page()
    {
        const bool preset = now_.dual_screen_preset != 0;
        const bool fills = preset && (now_.ds_keep_ratio || now_.integer_scale);
        const bool aligns = fills || (preset && now_.ds_same_size);
        auto only_if = [this](bool condition) {
            if (!condition)
                rows_.disable();
        };
        group(STR_common_scaling);
        toggle(STR_common_keep_ds_ratio, STR_common_each_screen_holds_256_192_inside_its_panel,
               &settings_t::ds_keep_ratio);
        only_if(preset);
        toggle(STR_presets_same_screen_size,
               STR_presets_both_screens_take_the_size_of_the_smaller_panel_so_they_line_up_exactly_fil,
               &settings_t::ds_same_size);
        only_if(preset);
        toggle(STR_common_integer_scale, STR_common_scales_by_a_whole_number_so_a_ds_pixel_is,
               &settings_t::integer_scale);
        only_if(preset);
        group(STR_common_this_device);
        toggle(STR_common_fill_width, STR_settings_let_this_screen_span_the_device_s_width_even,
               &settings_t::ds_internal_fill_width);
        only_if(fills);
        toggle(STR_common_fill_height, STR_settings_same_vertically, &settings_t::ds_internal_fill_height);
        only_if(fills);
        choice(STR_common_vertical_alignment, STR_settings_where_the_leftover_space_goes_on_the_device,
               names({ STR_common_top, STR_presets_centre, STR_common_bottom }), &settings_t::ds_internal_align);
        only_if(aligns);
    }

    void controls()
    {
        group(STR_settings_appearance);
        choice(STR_settings_pad_style, STR_settings_look_of_the_touch_buttons,
               names({ STR_settings_dark, STR_settings_light, STR_settings_outline }), &settings_t::pad_style);
        part(STR_settings_control_opacity, STR_settings_transparency_of_the_buttons_at_0_they_re,
             &settings_t::controls_alpha);
        toggle(STR_settings_show_start_select, STR_settings_shows_the_start_and_select_buttons_on_screen,
               &settings_t::show_start_select);
        choice(STR_settings_menu_button_position, STR_settings_where_to_place_the_button_that_opens_the_game,
               names({ STR_common_bottom, STR_common_top, STR_common_left, STR_common_right, STR_settings_hidden }),
               &settings_t::menu_button_pos);

        group(STR_settings_behavior);
        toggle(STR_settings_hide_when_a_gamepad_is_connected, STR_settings_hides_the_on_screen_buttons_when_a_controller,
               &settings_t::hide_controls_with_gamepad);
        toggle(STR_settings_vibrate_on_press, STR_settings_vibrates_when_touching_the_touch_buttons,
               &settings_t::haptic_feedback);
        toggle(STR_settings_no_d_pad_diagonals, STR_settings_the_d_pad_registers_only_4_directions_no,
               &settings_t::no_diagonals);
        toggle(STR_settings_presses_touch_the_screen, STR_settings_a_touch_button_also_registers_a_tap_on_the_ds,
               &settings_t::touch_through);
        // not "Disable Back button": see README.md
        zone(STR_settings_d_pad_touch_zone, STR_settings_enlarges_the_d_pad_s_sensitive_area_without,
             &settings_t::dpad_modifier);
        zone(STR_settings_button_touch_zone, STR_settings_enlarges_the_sensitive_area_of_the_face,
             &settings_t::button_modifier);

        group(STR_settings_special_buttons);
        const Names functions = names({ STR_settings_off, STR_common_fast_forward_2, STR_common_quick_save_2,
                                        STR_common_quick_load_2, STR_common_swap_screens, STR_common_swap_layouts_1_2,
                                        STR_settings_show_hide_buttons, STR_common_microphone_noise,
                                        STR_common_cycle_layouts, STR_common_turbo_rapid_fire });
        choice(STR_settings_special_button_i, STR_settings_function_of_the_1st_extra_on_screen_button, functions,
               &settings_t::extra_function_1);
        choice(STR_settings_special_button_ii, STR_settings_function_of_the_2nd_extra_on_screen_button, functions,
               &settings_t::extra_function_2);
        choice(STR_settings_special_button_iii, STR_settings_function_of_the_3rd_extra_on_screen_button, functions,
               &settings_t::extra_function_3);
    }

    void pad()
    {
        group(STR_settings_mapping);
        rows_.nav(tr(STR_settings_map_gamepad_buttons), tr(STR_settings_assign_each_ds_button_to_your_physical),
                  [this] { open(make_key_map_screen()); });
        rows_.nav(tr(STR_settings_view_controller_mapping), tr(STR_settings_check_the_default_mapping_for_known),
                  [this] { open(make_mapping_info_screen()); });

        group(STR_settings_rumble_and_sticks);
        choice(STR_settings_rumble_device, STR_settings_which_motor_to_use_for_rumble,
               names({ STR_common_none, STR_settings_controller, STR_settings_internal }), &settings_t::rumble);
        rows_.choice(tr(STR_settings_right_stick_mode), tr(STR_settings_function_of_the_right_analog_stick),
                     names({ STR_settings_off, STR_settings_fps_mode, STR_settings_stick_mode,
                             STR_settings_pointer_mode }),
                     now_.analog_stick_mode + 1, [this](int number) {
                         now_.analog_stick_mode = number - 1;
                         build();
                     });
        toggle(STR_settings_analog_triggers, STR_settings_uses_the_controller_s_l2_r2_triggers_as_the_ds_s_l_r,
               &settings_t::analog_triggers);
        part(STR_settings_stick_deadzone, STR_settings_threshold_before_the_stick_registers_movement,
             &settings_t::analog_deadzone);

        group(STR_settings_overlay);
        toggle(STR_settings_hide_already_mapped_buttons, STR_settings_removes_from_the_touch_pad_the_buttons_you,
               &settings_t::disable_mapped);
    }

    void audio()
    {
        const Names levels = names({ STR_settings_low, STR_settings_medium, STR_settings_high, STR_settings_very_high });
        group(STR_settings_sound);
        toggle(STR_settings_sound_enabled, STR_settings_enables_or_mutes_all_audio, &settings_t::sound);
        number(STR_settings_volume, STR_settings_overall_emulator_volume, &settings_t::volume, 0, 10);
        choice(STR_settings_audio_latency, STR_settings_lower_more_responsive_higher_fewer_dropouts, levels,
               &settings_t::audio_latency);
        group(STR_settings_microphone);
        toggle(STR_settings_use_device_microphone, STR_settings_uses_the_real_microphone_for_games_that,
               &settings_t::microphone);
        choice(STR_settings_microphone_level, STR_settings_microphone_capture_sensitivity, levels,
               &settings_t::microphone_level);
    }

    void system()
    {
        char nickname[NICKNAME_BYTES];
        settings_nickname(&now_, nickname);
        group(STR_settings_ds_firmware);
        rows_.entry(tr(STR_settings_nickname), tr(STR_settings_the_user_s_name_in_the_ds_firmware), nickname,
                    NDS_NICKNAME_UNITS, false, [this](const std::string &name) {
                        settings_set_nickname(&now_, name.c_str());
                        build();
                    });
        choice(STR_settings_system_language, STR_settings_firmware_language_some_games_read_it,
               names({ STR_language_japanese, STR_language_english, STR_language_french, STR_language_german,
                       STR_language_italian, STR_language_spanish }),
               &settings_t::language);
        choice(STR_settings_favorite_color, STR_settings_the_ds_firmware_theme_color,
               names({ STR_settings_slate_gray, STR_settings_mahogany, STR_settings_brown, STR_settings_lavender,
                       STR_settings_persian_orange, STR_settings_wood, STR_settings_khaki, STR_settings_mantis,
                       STR_settings_viridian, STR_settings_sea_green, STR_settings_moonstone, STR_settings_tufts_blue,
                       STR_settings_cerulean, STR_settings_toolbox, STR_settings_deep_lavender,
                       STR_settings_mulberry }),
               &settings_t::color);
        const Names months = names({ STR_settings_january, STR_settings_february, STR_settings_march,
                                     STR_settings_april, STR_settings_may, STR_settings_june, STR_settings_july,
                                     STR_settings_august, STR_settings_september, STR_settings_october,
                                     STR_settings_november, STR_settings_december });
        const int month = std::clamp(now_.birthday_month, 1, 12);
        rows_.nav(tr(STR_settings_birthday), tr(STR_settings_firmware_birthday_some_games_use_it_month_and),
                  [this, months, month] {
                      open_spins(tr(STR_settings_birthday),
                                 { { month, 1, 12, 150, months },
                                   { std::clamp(now_.birthday_day, 1, days_of(month)), 1, days_of(month), 60, {} } },
                                 [](std::vector<Spin> &spins) {
                                     spins[1].high = days_of(spins[0].value);
                                     spins[1].value = std::min(spins[1].value, spins[1].high);
                                 },
                                 [this](const std::vector<Spin> &spins) {
                                     now_.birthday_month = spins[0].value;
                                     now_.birthday_day = spins[1].value;
                                     build();
                                 });
                  },
                  trf(STR_birthday_month_day, months[static_cast<size_t>(month - 1)], now_.birthday_day));

        group(STR_settings_hardware);
        choice(STR_settings_slot_2_cartridge, STR_settings_accessory_in_the_gba_slot_rumble_pak_etc,
               names({ STR_common_none, STR_settings_gba_cartridge, STR_settings_sram_cartridge,
                       STR_settings_rumble_pak, STR_settings_motion_pack_official, STR_settings_motion_pack_homebrew }),
               &settings_t::slot2);
        toggle(STR_settings_use_system_time_rtc, STR_settings_the_ds_clock_uses_the_device_s_real_time,
               &settings_t::rtc_system_time);
        toggle(STR_settings_custom_ds_clock, STR_settings_uses_a_fixed_date_time_instead_of_the_system_s,
               &settings_t::custom_clock);
        if (now_.custom_clock)
            rows_.nav(tr(STR_settings_custom_date_time), tr(STR_settings_the_fixed_date_and_time_the_ds_clock_will_use),
                      [this] { choose_time(); }, clock_text());
    }

    // The app asks Android how the user writes dates; the texts of the states
    // have a form for each language.
    std::string clock_text() const
    {
        if (now_.custom_clock_time <= 0)
            return tr(STR_settings_not_set);
        const std::string pattern = tr(STR_state_dd_mm_yyyy_hh_mm);
        const size_t blank = pattern.find(' ');
        const std::time_t time = static_cast<std::time_t>(now_.custom_clock_time / 1000);
        return trf(STR_date_time_value, date_text(pattern.substr(0, blank), time),
                   date_text(pattern.substr(blank + 1), time));
    }

    void choose_time()
    {
        std::time_t time = now_.custom_clock_time > 0 ? static_cast<std::time_t>(now_.custom_clock_time / 1000)
                                                      : std::time(nullptr);
        std::tm at = {};
        localtime_r(&time, &at);
        const int year = std::clamp(at.tm_year + 1900, 1970, 2099);
        auto two = [](int value, int low, int high) { return Spin{ value, low, high, 44, {}, 2 }; };
        // the DS counts its years from 2000 to 2099; Android's dialog begins in 1900
        open_spins(tr(STR_settings_custom_date_time),
                   { { year, 1970, 2099, 60, {}, 4 }, two(at.tm_mon + 1, 1, 12),
                     two(at.tm_mday, 1, days_of(at.tm_mon + 1, year)), two(at.tm_hour, 0, 23), two(at.tm_min, 0, 59) },
                   [](std::vector<Spin> &spins) {
                       spins[2].high = days_of(spins[1].value, spins[0].value);
                       spins[2].value = std::min(spins[2].value, spins[2].high);
                   },
                   [this](const std::vector<Spin> &spins) {
                       std::tm chosen = {};
                       chosen.tm_year = spins[0].value - 1900;
                       chosen.tm_mon = spins[1].value - 1;
                       chosen.tm_mday = spins[2].value;
                       chosen.tm_hour = spins[3].value;
                       chosen.tm_min = spins[4].value;
                       chosen.tm_isdst = -1;
                       now_.custom_clock_time = static_cast<int64_t>(std::mktime(&chosen)) * 1000;
                       build();
                   });
    }

    void saves()
    {
        group(STR_settings_save_files);
        // A folder is chosen on Android, or by Thimsy: here is no file picker.
        // Without one the third place would only mean the app's own.
        Names places = names({ STR_settings_next_to_the_rom, STR_settings_app_storage, STR_settings_custom_folder });
        if (*now_.save_folder == 0 && now_.save_location != CUSTOM_FOLDER)
            places.pop_back();
        choice(STR_settings_location,
               STR_settings_where_game_saves_and_savestates_are_kept_next_to_the_rom_makes_them_visible, places,
               &settings_t::save_location);
        if (now_.save_location == CUSTOM_FOLDER) {
            char path[PATH_MAX];
            const bool known = saves_folder(now_.save_folder, "/storage", path, sizeof path) == 0;
            rows_.nav(tr(STR_settings_custom_folder),
                      *now_.save_folder == 0 ? tr(STR_settings_not_chosen) : known ? path : now_.save_folder, nullptr);
            rows_.disable();
        }

        group(STR_settings_autosave);
        choice(STR_settings_autosave, STR_settings_creates_an_automatic_savestate_periodically,
               names({ STR_settings_off, STR_settings_on_pause_suspend, STR_settings_every_5_min,
                       STR_settings_every_15_min, STR_settings_every_30_min }),
               &settings_t::autosave_mode);

        group(STR_settings_confirmations);
        toggle(STR_settings_confirm_state_overwrite, STR_settings_asks_for_confirmation_before_overwriting_a,
               &settings_t::overwrite_needs_confirm);
        toggle(STR_settings_confirm_state_load, STR_settings_asks_for_confirmation_before_loading_a,
               &settings_t::load_needs_confirm);

        group(STR_settings_save_compatibility);
        choice(STR_settings_rapid_fire_speed, STR_settings_rate_of_the_turbo_rapid_fire,
               names({ STR_settings_speed_1_fast, STR_settings_speed_2, STR_settings_speed_3, STR_settings_speed_4,
                       STR_settings_speed_5_slow }),
               &settings_t::autofire_speed);
        toggle(STR_settings_include_game_save_in_state, STR_settings_saves_the_game_s_save_sav_inside_the_savestate,
               &settings_t::backup_in_states);
        toggle(STR_settings_raw_sav_format, STR_settings_saves_the_sav_without_a_header_for, &settings_t::raw_sav);
    }

    void advanced()
    {
        group(STR_settings_performance);
        number(STR_settings_framerate_stabilizer, STR_settings_keeps_the_cpu_at_high_frequency_0_off,
               &settings_t::cpu_load, 0, 300, 10);
        toggle(STR_settings_sleep_on_render_thread, STR_settings_saves_battery_by_yielding_cpu_on_the_graphics,
               &settings_t::gl_thread_sleep);
        toggle(STR_settings_low_resolution_ui_textures, STR_settings_reduces_the_memory_the_interface_uses,
               &settings_t::low_res_textures);

        group(STR_settings_roms_and_data);
        toggle(STR_settings_unzip_zip_to_file, STR_settings_unzips_to_a_temporary_file_instead_of_to_ram,
               &settings_t::zip_caching);
        toggle(STR_settings_rom_auto_trim, STR_settings_trims_the_rom_s_padding_to_save_space, &settings_t::auto_trim);
        toggle(STR_settings_preload_rom_to_ram, STR_settings_loads_the_entire_rom_into_memory_faster_uses,
               &settings_t::preload_roms);
        toggle(STR_settings_ignore_gamecard_limit, STR_settings_allows_roms_that_exceed_the_standard,
               &settings_t::ignore_gamecard_limit);

        group(STR_settings_cheats_and_scripting);
        toggle(STR_settings_enable_cheats, STR_settings_enables_cheat_codes_action_replay, &settings_t::cheats);
        toggle(STR_settings_enable_lua_scripts, STR_settings_enables_running_lua_scripts, &settings_t::lua);
        toggle(STR_settings_auto_snap_in_control_editor, STR_settings_aligns_controls_automatically_when_moving_them,
               &settings_t::smart_edit);

        group(STR_settings_system);
        rows_.nav(tr(STR_common_system_tools), tr(STR_settings_install_ds_bios_export_data),
                  [this] { open(make_system_tools_screen()); });
        rows_.nav(tr(STR_settings_multiplayer_wifi), tr(STR_settings_local_multiplayer_status), [] {
            ui_confirm(tr(STR_settings_multiplayer_wifi), tr(STR_settings_the_emulator_does_not_support_local),
                       tr(STR_settings_got_it), false, nullptr);
        });
    }
};

}

ScreenPtr make_settings_screen(bool per_game) { return std::make_unique<SettingsScreen>(per_game); }
