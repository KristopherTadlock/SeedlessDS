// The states, the key map, and the screens that only show something.
#include <cmath>
#include <filesystem>

#include <sys/stat.h>
#include <utime.h>

#include "model/keymap.h"
#include "screens.h"
#include "tests.h"

namespace {

std::string state_file(int slot)
{
    return place + "/savestates/" + app_game() + "_" + std::to_string(slot) + ".dss";
}

void make_state(int slot, size_t size, time_t time)
{
    make_file(state_file(slot), std::string(size, 'x'));
    const utimbuf times = { time, time };
    utime(state_file(slot).c_str(), &times);
}

void test_dates()
{
    const time_t time = 1709208000; // 29 February 2024, 13:00 in Berlin
    CHECK_EQUAL(date_text("dd/MM/yyyy HH:mm", time), "29/02/2024 13:00");
    CHECK_EQUAL(date_text("yyyy/M/d H:mm", time - 23 * 86400 - 5 * 3600), "2024/2/6 8:00");
    CHECK_EQUAL(date_text("", time), "");
}

void test_save()
{
    test_start();
    std::filesystem::remove_all(place + "/savestates");
    make_state(0, 5000, 1709208000);
    make_state(9, 2048, 1709208000);
    show(make_state_screen(false));
    const std::string date = tr_is_chinese() ? "2024/02/29 13:00" : "29/02/2024 13:00";
    CHECK(on_screen(trf(STR_state_slot, 1)) && has(trf(STR_state_kb_2, date, 4)));
    CHECK(has(tr(STR_state_empty_press_to_save)));
    run_for(100);
    CHECK_EQUAL(core.pictures.size(), 1u); // of what is visible
    CHECK_EQUAL(core.pictures.at(0), std::string("User/savestates/") + app_game() + "_0.dss");
    press_times(KEY_DOWN, 5);
    press(KEY_RIGHT);
    CHECK(on_screen(tr(STR_state_slot_10)) && on_screen(tr(STR_common_quick)) && has(trf(STR_state_kb_2, date, 2)));
    run_for(100);
    CHECK_EQUAL(core.pictures.size(), 2u);

    // an empty slot; the core writes later
    const std::string slot = trf(STR_state_slot, 8);
    press(KEY_UP);
    core.saving = true;
    press(KEY_A);
    CHECK(called("state save 7"));
    run_for(300);
    CHECK(!on_screen(trf(STR_state_saved_to, slot))); // not before it is
    press(KEY_A);
    press(KEY_Y);
    CHECK(!called("state save 7")); // one after the other
    make_state(7, 3072, 1709208000 + 60);
    core.saving = false;
    run_for(300);
    CHECK(on_screen(trf(STR_state_saved_to, slot)));
    CHECK(has(trf(STR_state_kb_2, tr_is_chinese() ? "2024/02/29 13:01" : "29/02/2024 13:01", 3)));
    CHECK_EQUAL(core.pictures.size(), 3u);
    // the same slot again: the picture is a new one too
    press(KEY_A);
    CHECK(called("state save 7"));
    make_state(7, 3072, 1709208000 + 120);
    run_for(300);
    CHECK_EQUAL(core.pictures.size(), 4u);
    CHECK(ui_next_ms() > 1000); // it does not go on looking

    // a full card: nothing new is there when the core is done
    core.saving = true;
    press(KEY_A);
    CHECK(called("state save 7"));
    run_for(100);
    core.saving = false;
    run_for(300);
    CHECK(on_screen(trf(STR_state_could_not_save_to, slot)) && !on_screen(trf(STR_state_saved_to, slot)));
    CHECK_EQUAL(core.pictures.size(), 4u);

    // delete, which only a slot with a state has
    press(KEY_Y);
    CHECK(on_screen(trf(STR_common_delete_2, trf(STR_state_slot, 8))));
    press(KEY_A); // Cancel
    CHECK(!called("state delete 7"));
    press(KEY_Y);
    std::filesystem::remove(state_file(7)); // the fake app only notes it
    press(KEY_RIGHT);
    press(KEY_A);
    CHECK(called("state delete 7"));
    CHECK(on_screen(trf(STR_state_deleted, trf(STR_state_slot, 8))));
    press(KEY_Y);
    CHECK(!on_screen(tr(STR_state_this_permanently_deletes_the_savestate_in)));
    press(KEY_B);
    CHECK(!ui_is_open());
}

// Back while the core still writes: the menu says how it went.
void test_save_and_leave()
{
    for (bool good : { false, true })
        for (int back : { 1, 2 }) {
            test_start();
            core.saving = false;
            std::filesystem::remove_all(place + "/savestates");
            ui_open();
            ui_push(make_state_screen(false));
            frame();
            core.saving = true;
            press(KEY_A);
            press_times(KEY_B, back);
            run_for(300);
            CHECK(on_screen(tr(STR_state_pick_a_slot)));
            if (good)
                make_state(0, 1000, 1709208000);
            core.saving = false;
            run_for(300);
            if (good && back == 2) {
                CHECK(!ui_is_open()); // the second was for the menu
                continue;
            }
            CHECK(!on_screen(tr(STR_state_pick_a_slot)));
            CHECK(ui_is_open() && on_screen(tr(STR_menu_paused)));
            CHECK(on_screen(trf(good ? STR_state_saved_to : STR_state_could_not_save_to, trf(STR_state_slot, 1))));
        }
    if (tr_is_chinese())
        return;
    // a card that hangs does not keep the player
    test_start();
    core.saving = true;
    show(make_state_screen(false));
    press(KEY_A);
    press(KEY_B);
    run_for(2500);
    CHECK(ui_is_open());
    run_for(1000);
    CHECK(!ui_is_open());
    core.saving = false;
    make_state(0, 5000, 1709208000);
}

void test_load()
{
    test_start();
    core.pictures.clear();
    core.picture_result = -1; // none in the file: an icon, and no second try
    show(make_state_screen(true));
    run_for(100);
    CHECK_EQUAL(core.pictures.size(), 1u);
    press(KEY_RIGHT);
    press(KEY_A);
    CHECK(ui_is_open() && !called("state load 1")); // it is empty
    press(KEY_LEFT);
    press(KEY_A);
    CHECK(called("state load 0") && !ui_is_open());
    core.picture_result = 0;
}

void test_state_touch()
{
    test_start(480, 640); // one column
    fake.touch = true;
    show(make_state_screen(false));
    tap_text(trf(STR_state_slot, 3));
    CHECK(called("state save 2"));
    run_for(200);
    const Drawn *first = find_text(trf(STR_state_slot, 1));
    tap(480 - 40, first->y + first->h); // the bin
    CHECK(on_screen(trf(STR_common_delete_2, trf(STR_state_slot, 1))));
    tap_text(tr(STR_common_cancel));
    CHECK(!called("state save 0"));
    // without a touch screen there is no bin to hit
    fake.touch = false;
    show(make_state_screen(false));
    first = find_text(trf(STR_state_slot, 1));
    tap(480 - 40, first->y + first->h);
    CHECK(called("state save 0"));
}

// --- the key map ---

KeyMap key_map()
{
    KeyMap map;
    map.load(place);
    return map;
}

void test_key_map()
{
    test_start(640, 480);
    std::filesystem::remove(place + "/keymap.xml");
    show(make_key_map_screen());
    CHECK(on_screen(trf(STR_keymap_profile_2, 3)) && on_screen(trf(STR_keymap_ds_button, tr(STR_button_a))));

    // the first press is for A of the DS
    press(KEY_A);
    CHECK(on_screen(tr(STR_keymap_press_a_key)));
    CHECK(has(trf(STR_keymap_press_the_physical_button_for, tr(STR_button_a))));
    ui_key(104, 0);     // an end without a start is no press
    frame();
    CHECK(on_screen(tr(STR_keymap_press_a_key)));
    press(104);
    CHECK(!on_screen(tr(STR_keymap_press_a_key)) && on_screen("BUTTON_L2"));
    CHECK(called("keymap"));
    CHECK_EQUAL(key_map().key(4), 104);

    // a direction and Back are keys as others
    press(KEY_DOWN);
    press(KEY_A);
    press(KEY_UP);
    CHECK_EQUAL(key_map().key(5), KEY_UP);
    press(KEY_A);
    press(KEY_BACK);
    CHECK_EQUAL(key_map().key(5), KEY_BACK);
    CHECK(ui_is_open());

    // and is let go of
    press(KEY_Y);
    CHECK_EQUAL(key_map().key(5), NO_KEY);

    // the functions are behind the keys
    press_times(KEY_DOWN, 11);
    press(KEY_A);
    CHECK(has(trf(STR_keymap_press_the_physical_button_for, tr(STR_common_fast_forward))));
    press(KEY_GUIDE);
    CHECK_EQUAL(key_map().special(1), KEY_GUIDE);
    press_times(KEY_DOWN, 8);
    press(KEY_A);
    CHECK(has(trf(STR_keymap_press_the_physical_button_for, tr(STR_common_turbo_rapid_fire))));
    press(105);
    CHECK_EQUAL(key_map().special(9), 105);
    press(KEY_Y);
    CHECK(key_map().special(9) < 0);
    // the touch pointer comes without a key and can have one
    press(KEY_DOWN);
    CHECK(on_screen(tr(STR_linux_touch_pointer)) && !on_screen("BUTTON_THUMBR"));
    CHECK_EQUAL(key_map().special(10), NO_KEY);
    press(KEY_A);
    CHECK(has(trf(STR_keymap_press_the_physical_button_for, tr(STR_linux_touch_pointer))));
    press(106);
    CHECK_EQUAL(key_map().special(10), 106);

    // another profile has its own keys and a name
    press_times(KEY_UP, 40);
    press(KEY_RIGHT);
    CHECK_EQUAL(key_map().profile(), 1);
    CHECK_EQUAL(key_map().key(4), 96);
    CHECK(called("keymap") && on_screen(tr(STR_keymap_unnamed)));
    press(KEY_DOWN);
    press(KEY_A);
    enter_text("Pad 2");
    CHECK(on_screen("Pad 2"));
    CHECK_EQUAL(key_map().device(1), "Pad 2");
    CHECK_EQUAL(key_map().device(0), "");
    press(KEY_UP);
    press(KEY_LEFT);
    CHECK(on_screen(tr(STR_keymap_unnamed)) && on_screen("BUTTON_L2"));
    press(KEY_LEFT); // around
    CHECK_EQUAL(key_map().profile(), 2);

    tap_text(trf(STR_keymap_profile_2, 1));
    CHECK_EQUAL(key_map().profile(), 0);
    tap_text(tr(STR_common_clear)); // of the last row that is visible
    press(KEY_B);
    CHECK(!ui_is_open());

    // a folder that takes nothing: the list shows what the game has
    prefs_place = place + "/keymap.xml/none";
    fake.calls.clear();
    show(make_key_map_screen());
    fake.calls.clear();
    CHECK(on_screen("BUTTON_A"));
    press(KEY_A);
    press(104);
    CHECK(has(trf(STR_state_could_not_save_to, prefs_place)));
    CHECK(on_screen("BUTTON_A") && !on_screen("BUTTON_L2"));
    CHECK(!called("keymap"));
    ui_close_all();
    prefs_place.clear();
}

void test_capture_ends()
{
    test_start();
    show(make_key_map_screen());
    press(KEY_A);
    tap_text(std::string(tr(STR_common_cancel)) + " (10)");
    CHECK(!on_screen(tr(STR_keymap_press_a_key)));
    if (tr_is_chinese())
        return; // once is enough for ten seconds
    press(KEY_A);
    run_for(2500);
    CHECK(on_screen(std::string(tr(STR_common_cancel)) + " (8)"));
    run_for(8000);
    CHECK(!on_screen(tr(STR_keymap_press_a_key)) && ui_is_open());
}

// --- what is only read ---

// Whether the list says this of a button; it is moved until the row is seen.
static bool row_says(string_id_t button, string_id_t function)
{
    press_times(KEY_UP, 40);
    for (int i = 0; i < 40; i++) {
        for (const Drawn &left : drawn)
            for (const Drawn &right : drawn)
                if (left.text == tr(button) && right.text == tr(function) && right.x > left.x
                    && std::abs(left.y + left.h / 2 - right.y - right.h / 2) < 3)
                    return true;
        press(KEY_DOWN);
    }
    return false;
}

void test_mapping_info()
{
    test_start();
    show(make_mapping_info_screen());
    CHECK(on_screen(tr(STR_mappinginfoscreen_generic_controller)));
    std::set<std::string> texts = all_texts();
    CHECK(texts.count(tr(STR_mappinginfoscreen_r3)) && texts.count(tr(STR_mappinginfoscreen_physical_button)));
    CHECK(!texts.count(tr(STR_mappinginfoscreen_circle)));
    CHECK(texts.count(tr(STR_common_swap_screens)) && texts.count(tr(STR_common_cycle_layouts)));
    CHECK(!texts.count(tr(STR_common_swap_layouts_1_2)));
    // printed A is the right button here, and accepts in the menus
    CHECK(row_says(STR_button_a, STR_mappinginfoscreen_b_confirm_in_menus));
    CHECK(row_says(STR_button_b, STR_mappinginfoscreen_a_cancel_in_menus));
    CHECK(!row_says(STR_button_a, STR_mappinginfoscreen_a_cancel_in_menus));
    press_times(KEY_R1, 9);
    CHECK(on_screen(tr(STR_mappinginfoscreen_xperia_play)));
    // and the lower one there, which goes back
    CHECK(row_says(STR_button_x, STR_mappinginfoscreen_a_cancel));
    CHECK(row_says(STR_mappinginfoscreen_circle, STR_mappinginfoscreen_b_confirm));
    texts = all_texts();
    CHECK(texts.count(tr(STR_mappinginfoscreen_circle)) && !texts.count(tr(STR_mappinginfoscreen_r3)));
    press(KEY_L1);
    CHECK(on_screen(tr(STR_mappinginfoscreen_nvidia_shield)));
    CHECK(row_says(STR_button_a, STR_mappinginfoscreen_a_cancel) && row_says(STR_button_b, STR_mappinginfoscreen_b_confirm));
    CHECK(row_says(STR_button_x, STR_button_x) && row_says(STR_button_y, STR_button_y));
    press(KEY_B);
    CHECK(!ui_is_open());
}

void test_system_tools()
{
    test_start();
    make_file(place + "/system/nds_bios_arm7.bin", std::string(16384, 'x'));
    make_file(place + "/system/nds_bios_arm9.bin", std::string(4097, 'x'));
    show(make_system_tools_screen());
    const std::set<std::string> texts = all_texts();
    for (const char *name : { "nds_bios_arm7.bin", "nds_bios_arm9.bin", "nds_firmware.bin" })
        CHECK(texts.count(name));
    int good = 0, bad = 0;
    show(make_system_tools_screen());
    press_times(KEY_DOWN, 10);
    for (const Drawn &d : drawn) {
        good += d.text == tr(STR_tools_installed_correctly);
        bad += d.text == tr(STR_tools_missing_or_wrong_size);
    }
    CHECK_EQUAL(good, 1);
    CHECK_EQUAL(bad, 2);
    CHECK(!texts.count(tr(STR_tools_install_bios)) && !texts.count(tr(STR_tools_export_data_to_a_folder)));
}

void test_help()
{
    test_start(320, 240);
    show(make_help_screen());
    all_texts();
    // the end can be reached, and the start again
    std::string last = tr(STR_help_about_body);
    last = last.substr(last.size() - 4);
    press_times(KEY_RIGHT, 60);
    CHECK(screen_texts().find(last) != std::string::npos);
    press_times(KEY_LEFT, 60);
    if (!tr_is_chinese())
        CHECK(on_screen("CONTROLS"));
    CHECK(screen_texts().find(last) == std::string::npos);
}

void test_licenses()
{
    test_start(640, 480);
    licenses_folder = licenses;
    show(make_licenses_screen());
    const std::set<std::string> names = all_texts();
    CHECK(names.count("GPL-3.0") && names.count("00-SeedlessDS-notices") && !names.count("GPL-3.0.txt"));
    show(make_licenses_screen());
    find_row("GPL-3.0");
    tap_text("GPL-3.0");
    CHECK(screen_texts().find("GNU GENERAL PUBLIC LICENSE") != std::string::npos);
    press_times(KEY_RIGHT, 200);
    CHECK(screen_texts().find("why-not-lgpl") != std::string::npos);
    press(KEY_B);
    CHECK(on_screen("GPL-3.0"));

    licenses_folder = place + "/missing";
    show(make_licenses_screen());
    CHECK(has(tr(STR_licenses_load_error)));
    press(KEY_B);
    CHECK(!ui_is_open());
}

void test_sizes()
{
    static const struct { int width, height; } sizes[] = { { 320, 240 }, { 480, 320 }, { 720, 720 }, { 480, 640 },
                                                           { 1920, 1080 } };
    licenses_folder = licenses;
    for (const auto &size : sizes) {
        test_start(size.width, size.height);
        fake.touch = true;
        show(make_state_screen(false));
        all_texts();
        show(make_state_screen(true));
        all_texts();
        show(make_key_map_screen());
        all_texts();
        press(KEY_A);
        show(make_mapping_info_screen());
        for (int i = 0; i < 5; i++) {
            all_texts();
            press(KEY_R1);
        }
        show(make_system_tools_screen());
        all_texts();
        show(make_help_screen());
        all_texts();
    }
}

}

void test_screens()
{
    test_dates();
    test_save();
    test_save_and_leave();
    test_load();
    test_state_touch();
    test_key_map();
    test_capture_ends();
    test_mapping_info();
    test_system_tools();
    test_help();
    test_licenses();
    test_sizes();
}
