// The settings: each row changes the setting it names and nothing else, at the
// moment the app does it, and the rows that are only for Android are not there.
#include <cmath>
#include <functional>

#include "model/settings.h"
#include "tests.h"

namespace {

enum { VIDEO, SCREENS, CONTROLS, PAD, AUDIO, SYSTEM, SAVES, ADVANCED, ACHIEVEMENTS, LICENSES };

const string_id_t titles[] = {
    STR_settings_video, STR_settings_screens, STR_settings_on_screen_controls, STR_settings_physical_controller,
    STR_settings_audio, STR_settings_ds_system, STR_settings_saves_and_states, STR_settings_advanced,
    STR_common_retroachievements_2, STR_settings_licenses,
};

using Change = std::function<void(settings_t &)>;

struct RowTest {
    int category;
    string_id_t title;
    enum { TOGGLE, CHOOSE, STEP } kind;
    int number;             // the place among the choices, or the steps
    Change expected;
    Change before = nullptr;
};

#define SWITCH(category, title, field) \
    { category, title, RowTest::TOGGLE, 0, [](settings_t &s) { s.field = !s.field; } }
#define CHOICE(category, title, number, field, value) \
    { category, title, RowTest::CHOOSE, number, [](settings_t &s) { s.field = value; } }
#define STEPS(category, title, number, field, value) \
    { category, title, RowTest::STEP, number, [](settings_t &s) { s.field = value; } }

void manual_layout(settings_t &s) { s.dual_screen_preset = 0; }

const RowTest rows[] = {
    CHOICE(VIDEO, STR_settings_frameskip, 1, frameskip_type, 1),
    STEPS(VIDEO, STR_settings_frameskip_value, 3, frameskip_value, 7),
    SWITCH(VIDEO, STR_settings_safe_frameskip, frameskip_safe),
    CHOICE(VIDEO, STR_settings_max_fast_forward_speed, 5, fast_forward_speed, 6),   // 5x
    CHOICE(VIDEO, STR_settings_max_fast_forward_speed, 12, fast_forward_speed, 5),  // unlimited
    SWITCH(VIDEO, STR_settings_fast_forward_as_toggle, fast_forward_toggle),
    SWITCH(VIDEO, STR_settings_fast_forward_indicator, show_fast_forward_indicator),
    { VIDEO, STR_settings_internal_3d_resolution, RowTest::CHOOSE, 0, [](settings_t &s) {
         s.internal_resolution = 0;
         s.hires_3d = 0;
     } },
    CHOICE(VIDEO, STR_settings_internal_3d_resolution, 2, internal_resolution, 4),  // 3x
    CHOICE(VIDEO, STR_settings_internal_3d_resolution, 7, internal_resolution, 3),  // 8x
    SWITCH(VIDEO, STR_settings_dynamic_3d_resolution, dynamic_resolution),
    SWITCH(VIDEO, STR_settings_multi_threaded_3d_render, threaded_3d),
    SWITCH(VIDEO, STR_settings_16_bit_render, textures_16bit),
    SWITCH(VIDEO, STR_settings_disable_edge_marking, disable_edge_marking),
    SWITCH(VIDEO, STR_settings_interframe_blending, blend),
    SWITCH(VIDEO, STR_settings_keep_main_screen_on_top, fix_main_screen),
    SWITCH(VIDEO, STR_settings_show_fps, show_fps),
    SWITCH(VIDEO, STR_settings_show_3d_resolution, show_scale),
    SWITCH(VIDEO, STR_settings_fps_with_transparent_background, fps_transparent),

    { SCREENS, STR_common_preset, RowTest::CHOOSE, 2, [](settings_t &s) {
         s.dual_screen_preset = 2;
         s.single_screen = 1;
         s.single_bottom = 1;
         s.layout = 4;
         s.swap_screens = 0;
         s.external_display_type = 2;
         s.external_display_screen = 0;
     }, [](settings_t &s) { s.swap_screens = 1; } },
    { SCREENS, STR_common_preset, RowTest::CHOOSE, 1, [](settings_t &s) {
         s.dual_screen_preset = 1;
         s.single_screen = 1;
         s.single_bottom = 0;
         s.layout = 4;
         s.external_display_type = 2;
         s.external_display_screen = 1;
     }, manual_layout },
    CHOICE(SCREENS, STR_common_preset, 0, dual_screen_preset, 0),
    { SCREENS, STR_settings_screen_layout, RowTest::CHOOSE, 2, [](settings_t &s) { s.layout = 2; }, manual_layout },
    { SCREENS, STR_settings_second_layout, RowTest::CHOOSE, 1, [](settings_t &s) { s.layout2 = 1; }, manual_layout },
    CHOICE(SCREENS, STR_settings_rotation, 3, rotation_mode, 3),
    { SCREENS, STR_settings_image_filter, RowTest::CHOOSE, 10, [](settings_t &s) {
         snprintf(s.filter, sizeof s.filter, "sharp_bilinear+nds_color");
     } },
    { SCREENS, STR_settings_image_filter, RowTest::CHOOSE, 7, [](settings_t &s) {
         snprintf(s.filter, sizeof s.filter, "FXAA HQ");
     } },
    SWITCH(SCREENS, STR_common_swap_screens, swap_screens),
    { SCREENS, STR_settings_single_screen, RowTest::CHOOSE, 2, [](settings_t &s) {
         s.single_screen = 1;
         s.single_bottom = 1;
     }, manual_layout },
    { SCREENS, STR_settings_single_screen, RowTest::CHOOSE, 1, [](settings_t &s) { s.single_screen = 1; }, manual_layout },
    { SCREENS, STR_common_integer_scale, RowTest::TOGGLE, 0, [](settings_t &s) { s.integer_scale = 1; }, manual_layout },

    CHOICE(CONTROLS, STR_settings_pad_style, 2, pad_style, 2),
    STEPS(CONTROLS, STR_settings_control_opacity, -2, controls_alpha, 43 / 100.0f),
    SWITCH(CONTROLS, STR_settings_show_start_select, show_start_select),
    CHOICE(CONTROLS, STR_settings_menu_button_position, 4, menu_button_pos, 4),
    SWITCH(CONTROLS, STR_settings_hide_when_a_gamepad_is_connected, hide_controls_with_gamepad),
    SWITCH(CONTROLS, STR_settings_vibrate_on_press, haptic_feedback),
    SWITCH(CONTROLS, STR_settings_no_d_pad_diagonals, no_diagonals),
    SWITCH(CONTROLS, STR_settings_presses_touch_the_screen, touch_through),
    STEPS(CONTROLS, STR_settings_d_pad_touch_zone, 1, dpad_modifier, 1 + 31 / 50.0f),
    STEPS(CONTROLS, STR_settings_button_touch_zone, -1, button_modifier, 1 + 29 / 50.0f),
    CHOICE(CONTROLS, STR_settings_special_button_i, 1, extra_function_1, 1),
    CHOICE(CONTROLS, STR_settings_special_button_ii, 5, extra_function_2, 5),
    CHOICE(CONTROLS, STR_settings_special_button_iii, 9, extra_function_3, 9),

    CHOICE(PAD, STR_settings_rumble_device, 1, rumble, 1),
    CHOICE(PAD, STR_settings_right_stick_mode, 3, analog_stick_mode, 2),
    SWITCH(PAD, STR_settings_analog_triggers, analog_triggers),
    STEPS(PAD, STR_settings_stick_deadzone, 25, analog_deadzone, 30 / 100.0f),
    SWITCH(PAD, STR_settings_hide_already_mapped_buttons, disable_mapped),

    SWITCH(AUDIO, STR_settings_sound_enabled, sound),
    STEPS(AUDIO, STR_settings_volume, -4, volume, 6),
    CHOICE(AUDIO, STR_settings_audio_latency, 0, audio_latency, 0),
    SWITCH(AUDIO, STR_settings_use_device_microphone, microphone),
    CHOICE(AUDIO, STR_settings_microphone_level, 3, microphone_level, 3),

    CHOICE(SYSTEM, STR_settings_system_language, 3, language, 3),
    CHOICE(SYSTEM, STR_settings_favorite_color, 15, color, 15),
    CHOICE(SYSTEM, STR_settings_slot_2_cartridge, 3, slot2, 3),
    SWITCH(SYSTEM, STR_settings_use_system_time_rtc, rtc_system_time),
    SWITCH(SYSTEM, STR_settings_custom_ds_clock, custom_clock),

    CHOICE(SAVES, STR_settings_location, 1, save_location, 1),
    CHOICE(SAVES, STR_settings_autosave, 3, autosave_mode, 3),
    SWITCH(SAVES, STR_settings_confirm_state_overwrite, overwrite_needs_confirm),
    SWITCH(SAVES, STR_settings_confirm_state_load, load_needs_confirm),
    CHOICE(SAVES, STR_settings_rapid_fire_speed, 4, autofire_speed, 4),
    SWITCH(SAVES, STR_settings_include_game_save_in_state, backup_in_states),
    SWITCH(SAVES, STR_settings_raw_sav_format, raw_sav),

    STEPS(ADVANCED, STR_settings_framerate_stabilizer, 3, cpu_load, 30),
    SWITCH(ADVANCED, STR_settings_sleep_on_render_thread, gl_thread_sleep),
    SWITCH(ADVANCED, STR_settings_low_resolution_ui_textures, low_res_textures),
    SWITCH(ADVANCED, STR_settings_unzip_zip_to_file, zip_caching),
    SWITCH(ADVANCED, STR_settings_rom_auto_trim, auto_trim),
    SWITCH(ADVANCED, STR_settings_preload_rom_to_ram, preload_roms),
    SWITCH(ADVANCED, STR_settings_ignore_gamecard_limit, ignore_gamecard_limit),
    SWITCH(ADVANCED, STR_settings_enable_cheats, cheats),
    SWITCH(ADVANCED, STR_settings_enable_lua_scripts, lua),
    SWITCH(ADVANCED, STR_settings_auto_snap_in_control_editor, smart_edit),
};

void open_settings(bool per_game = false) { show(make_settings_screen(per_game)); }

void open_category(int category)
{
    // Right goes through all of them, also from one row to the next
    press_times(KEY_RIGHT, category);
    press(KEY_A);
    frame();
    CHECK(on_screen(tr(titles[category])));
}

std::string difference(const settings_t &have, const settings_t &want)
{
    std::string text;
#define INT(name, field, value) if (have.field != want.field) \
        text += std::string(name) + " is " + std::to_string(have.field) + ", wanted " + std::to_string(want.field) + "; ";
#define BOOLEAN INT
#define FLOAT INT
#define LONG INT
#define STRING(name, field, value) if (std::string(have.field) != want.field) \
        text += std::string(name) + " is " + have.field + ", wanted " + want.field + "; ";
#define NICKNAME(name, field, value)
#include "settings_keys.h"
    return text;
}

void test_each_row()
{
    for (const RowTest &row : rows) {
        test_start(1280, 720);
        // so that a tapped row is not one behind another text of the same words
        if (row.before != nullptr)
            row.before(fake.global);
        fake.settings = fake.global;
        settings_t want = fake.global;
        row.expected(want);
        const std::string name = std::string(tr(titles[row.category])) + ": " + tr(row.title);

        open_settings();
        open_category(row.category);
        if (row.category == PAD)
            press(KEY_DOWN);
        find_row(tr(row.title));
        tap_row(tr(row.title));
        if (row.kind == RowTest::CHOOSE) {
            press_times(KEY_UP, 20);
            press_times(KEY_DOWN, row.number);
            press(KEY_A);
        } else if (row.kind == RowTest::STEP) {
            press_times(row.number < 0 ? KEY_LEFT : KEY_RIGHT, std::abs(row.number));
        }
        CHECK(!called("save 0")); // not yet, as in the app
        press(KEY_B);
        CHECK(on_screen(tr(STR_common_open)) && on_screen(tr(titles[row.category])));
        CHECK(!called("save 0"));
        press(KEY_B);
        CHECK(!ui_is_open());
        if (!called("save 0") || !settings_equal(fake.global, want)) {
            check_failures++;
            std::cerr << "FAILED: " << name << ": " << difference(fake.global, want) << "\n";
        }
    }
}

// A card that is full: the player hears of it, once.
void test_not_written()
{
    const std::string message = trf(STR_state_could_not_save_to, app_prefs_folder());
    test_start();
    fake.save_result = -1;
    ui_open();
    ui_push(make_settings_screen(false));
    frame();
    open_category(AUDIO);
    press(KEY_A);
    press(KEY_B);
    CHECK(!has(message));
    press(KEY_B);
    CHECK(called("save 0") && !called("save 0"));
    CHECK(ui_is_open() && on_screen(tr(STR_menu_paused)) && has(message));

    // back to the global ones
    test_start();
    fake.per_game = true;
    fake.save_result = -1;
    ui_open();
    ui_push(make_settings_screen(true));
    frame();
    press(KEY_UP);
    press(KEY_A);
    press(KEY_RIGHT);
    press(KEY_A);
    CHECK(called("clear"));
    CHECK(ui_is_open() && on_screen(tr(STR_menu_paused)) && has(message));
}

// What the app has for Android only, and here would do nothing or mislead.
void test_hidden_rows()
{
    static const struct {
        int category;
        std::vector<string_id_t> hidden, shown;
    } wanted[] = {
        { SCREENS, { STR_settings_screen_layout, STR_settings_single_screen, STR_settings_external_screen_mode },
          { STR_settings_some_settings_are_hidden_the_preset_owns_them, STR_settings_dualscreen_presets_config } },
        { CONTROLS, { STR_settings_disable_back_button }, { STR_settings_special_button_iii } },
        { SAVES, { STR_settings_autoload_last_game, STR_settings_custom_folder }, { STR_settings_raw_sav_format } },
        { ADVANCED, { STR_settings_diagnostic_log, STR_settings_box_art, STR_settings_use_alt_app_icon },
          { STR_common_system_tools, STR_settings_multiplayer_wifi } },
    };
    for (const auto &category : wanted) {
        test_start(1280, 720);
        open_settings();
        open_category(category.category);
        const std::set<std::string> texts = all_texts();
        for (string_id_t id : category.hidden)
            if (texts.count(tr(id))) {
                check_failures++;
                std::cerr << "FAILED: \"" << tr(id) << "\" should be hidden\n";
            }
        for (string_id_t id : category.shown)
            if (!texts.count(tr(id))) {
                check_failures++;
                std::cerr << "FAILED: \"" << tr(id) << "\" is missing\n";
            }
    }
    // the clock's row only with the clock, the folder's only with the folder
    test_start(1280, 720);
    fake.global.custom_clock = 1;
    fake.global.save_location = 2;
    snprintf(fake.global.save_folder, sizeof fake.global.save_folder, "/media/card/saves");
    open_settings();
    open_category(SYSTEM);
    CHECK(all_texts().count(tr(STR_settings_not_set)));
    press(KEY_B);
    press(KEY_RIGHT);
    press(KEY_A);
    CHECK(on_screen("/media/card/saves") && on_screen(tr(STR_settings_custom_folder)));
}

void test_exclusive_rows()
{
    test_start(1280, 720);
    fake.global.dynamic_resolution = 1;
    open_settings();
    open_category(VIDEO);
    CHECK(on_screen(tr(STR_settings_off_while_dynamic_3d_resolution_is_on_the_two_never_run_together)));
    tap_row(tr(STR_settings_frameskip));
    CHECK(!on_screen(tr(STR_settings_automatic))); // no choices
    find_row(tr(STR_settings_dynamic_3d_resolution));
    tap_row(tr(STR_settings_dynamic_3d_resolution));
    press_times(KEY_UP, 20);
    tap_row(tr(STR_settings_frameskip));
    CHECK(on_screen(tr(STR_settings_automatic)));
    press(KEY_DOWN);
    press(KEY_DOWN);
    press(KEY_A);
    find_row(tr(STR_settings_off_while_frameskip_is_on_the_two_never_run_together));
    press(KEY_B);
    press(KEY_B);
    CHECK_EQUAL(fake.global.frameskip_type, 2);
    CHECK_EQUAL(fake.global.dynamic_resolution, 0);
}

void test_preset_page()
{
    test_start(1280, 720);
    open_settings();
    open_category(SCREENS);
    tap_row(tr(STR_settings_dualscreen_presets_config));
    CHECK(on_screen(tr(STR_common_keep_ds_ratio)));
    // filling needs a ratio or whole numbers first
    tap_row(tr(STR_common_fill_width));
    tap_row(tr(STR_common_keep_ds_ratio));
    tap_row(tr(STR_presets_same_screen_size));
    tap_row(tr(STR_common_fill_height));
    tap_row(tr(STR_common_vertical_alignment));
    press(KEY_UP);
    press(KEY_A);
    press(KEY_B);
    // back at the row it came from
    CHECK(on_screen(tr(STR_settings_dualscreen_presets_config)) && !on_screen(tr(STR_common_fill_width)));
    press(KEY_A);
    CHECK(on_screen(tr(STR_common_keep_ds_ratio)));
    press(KEY_B);
    press(KEY_B);
    press(KEY_B);
    CHECK_EQUAL(fake.global.ds_internal_fill_width, 0);
    CHECK_EQUAL(fake.global.ds_keep_ratio, 1);
    CHECK_EQUAL(fake.global.ds_same_size, 0);
    CHECK_EQUAL(fake.global.ds_internal_fill_height, 1);
    CHECK_EQUAL(fake.global.ds_internal_align, 1);

    // without a preset nothing of it counts, and nothing can be changed
    test_start(1280, 720);
    fake.global.dual_screen_preset = 0;
    open_settings();
    open_category(SCREENS);
    tap_row(tr(STR_settings_dualscreen_presets_config));
    for (string_id_t id : { STR_common_keep_ds_ratio, STR_presets_same_screen_size, STR_common_integer_scale,
                            STR_common_fill_width, STR_common_fill_height, STR_common_vertical_alignment })
        tap_row(tr(id));
    press_times(KEY_B, 3);
    CHECK(!ui_is_open() && !called("save 0"));
}

void test_scopes()
{
    // nothing changed: nothing written, and the game gets no settings of its own
    test_start();
    open_settings(true);
    CHECK(on_screen(trf(STR_common_only_for, app_game(), tr(STR_menu_global))));
    CHECK(on_screen(tr(STR_settings_per_game_settings)));
    open_category(AUDIO);
    press(KEY_B);
    press(KEY_B);
    CHECK(!ui_is_open() && !called("save 1") && !fake.per_game);

    open_settings(true);
    open_category(AUDIO);
    press(KEY_A);
    press(KEY_B);
    press(KEY_B);
    CHECK(called("save 1") && !called("save 0"));
    CHECK_EQUAL(fake.settings.sound, 0);
    CHECK_EQUAL(fake.global.sound, 1);

    // the global ones are not those of the game
    open_settings();
    CHECK(on_screen(tr(STR_settings_global)) && !on_screen(tr(STR_settings_reset_to_global_settings_2)));
    open_category(AUDIO);
    tap_row(tr(STR_settings_volume));
    press(KEY_LEFT);
    press(KEY_B);
    press(KEY_B);
    CHECK(called("save 0"));
    CHECK_EQUAL(fake.global.volume, 9);
    CHECK_EQUAL(fake.global.sound, 1);
    CHECK_EQUAL(fake.settings.volume, 10);

    // back to them, with the pad alone
    open_settings(true);
    CHECK(on_screen(trf(STR_common_only_for, app_game(), tr(STR_common_active_2))));
    press(KEY_UP);
    press(KEY_A);
    CHECK(on_screen(tr(STR_common_reset)));
    press(KEY_A); // Cancel
    CHECK(ui_is_open() && fake.per_game);
    press(KEY_A);
    press(KEY_RIGHT);
    press(KEY_A);
    CHECK(called("clear") && !fake.per_game && !ui_is_open());
    CHECK(!called("save 1"));

    // what was changed before goes with the others
    open_settings(true);
    open_category(AUDIO);
    press(KEY_A);
    press(KEY_B);
    press(KEY_UP);
    press_times(KEY_UP, 10);
    press(KEY_A);
    press(KEY_RIGHT);
    press(KEY_A);
    CHECK(called("clear") && !fake.per_game && !ui_is_open());
    CHECK(!called("save 1"));

    // the program ends with the screen open
    open_settings();
    open_category(AUDIO);
    press(KEY_A);
    CHECK(!called("save 0"));
    ui_stop();
    CHECK(called("save 0") && !fake.global.sound);
}

void test_before_other_screens()
{
    test_start(1280, 720);
    open_settings();
    open_category(PAD);
    tap_row(tr(STR_settings_analog_triggers));
    tap_row(tr(STR_settings_map_gamepad_buttons));
    CHECK(called("save 0"));
    CHECK(on_screen(tr(STR_keymap_map_controller)));
    press(KEY_B);
    CHECK(on_screen(tr(STR_settings_map_gamepad_buttons)));
    press(KEY_B);
    press(KEY_B);
    CHECK(!called("save 0")); // it is saved already
}

void test_ds_system()
{
    test_start(1280, 720);
    fake.global.birthday_month = 1;
    fake.global.birthday_day = 31;
    fake.global.custom_clock = 1;
    fake.global.custom_clock_time = 1709208000000; // 29 February 2024, 13:00 in Berlin
    open_settings();
    open_category(SYSTEM);

    tap_row(tr(STR_settings_nickname));
    press_times(67, 12); // backspace
    enter_text("\xe3\x81\x8f\xe3\x81\xbe" "123456789");
    char name[NICKNAME_BYTES];

    find_row(tr(STR_settings_birthday));
    CHECK(on_screen(trf(STR_birthday_month_day, tr(STR_settings_january), 31)));
    tap_row(tr(STR_settings_birthday));
    press(KEY_UP); // February has no 31
    CHECK(on_screen(tr(STR_settings_february)) && on_screen("29") && !on_screen("31"));
    press(KEY_RIGHT);
    press(KEY_UP); // around
    CHECK(on_screen("1"));
    press(KEY_DOWN);
    press(KEY_A);
    CHECK(on_screen(trf(STR_birthday_month_day, tr(STR_settings_february), 29)));

    find_row(tr(STR_settings_custom_date_time));
    const std::string date = tr_is_chinese() ? "2024/02/29" : "29/02/2024";
    CHECK(on_screen(trf(STR_date_time_value, date, "13:00")));
    tap_row(tr(STR_settings_custom_date_time));
    press(KEY_DOWN); // 2023 has no such day
    CHECK(on_screen("2023") && on_screen("28"));
    press_times(KEY_RIGHT, 3);
    press(KEY_UP);
    press(KEY_RIGHT);
    press(KEY_DOWN);
    press(KEY_B);
    CHECK(on_screen(trf(STR_date_time_value, date, "13:00"))); // cancelled
    tap_row(tr(STR_settings_custom_date_time));
    press(KEY_DOWN);
    press_times(KEY_RIGHT, 3);
    press(KEY_UP);
    press(KEY_RIGHT);
    press(KEY_DOWN);
    press(KEY_A);
    press(KEY_B);
    press(KEY_B);
    settings_nickname(&fake.global, name);
    CHECK_EQUAL(std::string(name), "\xe3\x81\x8f\xe3\x81\xbe" "12345678");
    CHECK_EQUAL(fake.global.birthday_month, 2);
    CHECK_EQUAL(fake.global.birthday_day, 29);
    CHECK_EQUAL(static_cast<long long>(fake.global.custom_clock_time), 1677592740000LL); // 28.02.2023 14:59
}

void test_sizes()
{
    // frame() fails for each text that is not inside the display
    static const struct { int width, height, turn; } sizes[] = {
        { 320, 240, 0 }, { 480, 320, 0 }, { 640, 480, 0 }, { 720, 720, 0 }, { 480, 640, 0 }, { 1920, 1080, 0 },
        { 640, 480, 90 },
    };
    for (const auto &size : sizes) {
        test_start(size.width, size.height);
        fake.turn = size.turn;
        fake.touch = true;
        fake.global.custom_clock = 1;
        fake.global.save_location = 2;
        fake.global.dual_screen_preset = size.width == 640 ? 1 : 0;
        fake.settings = fake.global;
        for (int category = VIDEO; category <= ADVANCED; category++) {
            open_settings(category % 2 != 0);
            all_texts();
            press_times(KEY_UP, 20);
            press_times(KEY_DOWN, 1);
            open_settings();
            open_category(category);
            CHECK(all_texts().size() > 5);
        }
    }
}

}

void test_settings()
{
    test_each_row();
    test_hidden_rows();
    test_exclusive_rows();
    test_preset_page();
    test_scopes();
    test_not_written();
    test_before_other_screens();
    test_ds_system();
    test_sizes();
}
