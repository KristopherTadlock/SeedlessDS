// The cheats: what the texts and codes become, and the two lists.
#include "cheat_list.h"
#include "tests.h"

namespace {

std::string joined(const std::vector<std::string> &lines)
{
    std::string all;
    for (const std::string &line : lines)
        all += line + "|";
    return all;
}

void test_codes()
{
    using Codes = std::vector<int32_t>;
    CHECK(parse_cheat("0200ABCD 00000001") == Codes({ 0x0200abcd, 1 }));
    CHECK(parse_cheat("  9200abcd\n\tffffffff \r\n D2000000 0 ")
          == Codes({ static_cast<int32_t>(0x9200abcd), -1, static_cast<int32_t>(0xd2000000), 0 }));
    CHECK(parse_cheat("0x 1") == std::nullopt);         // x is a letter
    CHECK(parse_cheat("02-00 (1)") == Codes({ 0x0200, 1 }));
    CHECK(parse_cheat("1234567890 1") == Codes({ 0x34567890, 1 })); // cut, as the app does
    CHECK(parse_cheat("7FFFFFFFFFFFFFFF 1") == Codes({ -1, 1 }));
    CHECK(parse_cheat("8000000000000000 1") == std::nullopt);
    CHECK(parse_cheat("0200ABCD") == std::nullopt);     // half a pair
    CHECK(parse_cheat("0200ABCD 0000000G") == std::nullopt);
    CHECK(parse_cheat("-- 1") == std::nullopt);
    CHECK(parse_cheat("") == std::nullopt && parse_cheat(" \n") == std::nullopt);
    CHECK_EQUAL(joined(split_cheat("1 2 zz 3 4")), "00000001 00000002|zz 00000003|00000004|");
    const int32_t codes[] = { -1, 2, 3 };
    CHECK_EQUAL(joined(cheat_lines(codes, 3)), "FFFFFFFF 00000002|00000003 00000000|");
}

void test_names()
{
    const std::string bad = "\xef\xbf\xbd";
    CHECK_EQUAL(cheat_text("  Gold \n"), "Gold");
    CHECK_EQUAL(cheat_text(nullptr), "");
    CHECK_EQUAL(cheat_text("\xe3\x83\x9d\xe3\x82\xb1"), "\xe3\x83\x9d\xe3\x82\xb1");
    CHECK_EQUAL(cheat_text("\xf0\x9f\x8e\xae"), "\xf0\x9f\x8e\xae");
    CHECK_EQUAL(cheat_text("a\xff" "b"), "a" + bad + "b");
    CHECK_EQUAL(cheat_text("a\xe3\x83"), "a" + bad);            // cut off
    CHECK_EQUAL(cheat_text("\xc0\xaf"), bad + bad);             // too long a form
    CHECK_EQUAL(cheat_text("\xed\xa0\x80"), bad + bad + bad);   // half a pair of UTF-16
    CHECK_EQUAL(upper_case("a\xc3\xa9\xc3\xb7z\xe3\x83\x9d"), "A\xc3\x89\xc3\xb7Z\xe3\x83\x9d");
}

const char japanese[] = "\xe6\x89\x80\xe6\x8c\x81\xe9\x87\x91\xe6\x9c\x80\xe5\xa4\xa7";     // 所持金最大
const char chinese[] = "\xe6\x97\xa0\xe9\x99\x90\xe7\x94\x9f\xe5\x91\xbd";                  // 无限生命

void small_database()
{
    ui_stop(); // the last one is still for the core of the last test
    core = FakeCore();
    core.folders = { { "Money" }, { "Empty" }, { "Speed", true } };
    core.cheats = { { japanese, "a note", 0 }, { "Slow", "", 2, true }, { "Lost", "", -1 }, { chinese, "", 0 },
                    { "Fast", "", 2 }, { "Odd", "", 7 } };
}

void test_database()
{
    small_database();
    std::string order;
    for (const CheatRow &row : cheat_database_rows(nullptr))
        order += std::string(row.is_header() ? "#" : "") + std::to_string(row.index) + " ";
    CHECK_EQUAL(order, "#0 0 3 #2 1 4 #3 2 5 ");

    test_start(640, 480);
    show(make_cheats_screen());
    CHECK(on_screen(trf(STR_common_active, 1)));
    CHECK(on_screen("MONEY") && on_screen(japanese) && on_screen("a note") && on_screen(chinese));
    CHECK(!on_screen("EMPTY"));
    press(KEY_A);
    CHECK(core.cheats[0].enabled && on_screen(trf(STR_common_active, 2)));
    press_times(KEY_DOWN, 3);
    press(KEY_A); // Fast, so not Slow
    CHECK(core.cheats[4].enabled && !core.cheats[1].enabled && core.cheats[0].enabled);
    press(KEY_A);
    CHECK(!core.cheats[4].enabled && !core.cheats[1].enabled);
    tap_text("Slow");
    CHECK(core.cheats[1].enabled);
    CHECK_EQUAL(core.updates, 0);
    press(KEY_B);
    CHECK(!ui_is_open());
    CHECK_EQUAL(core.updates, 1);

    // nothing changed: the database is not written
    show(make_cheats_screen());
    press(KEY_B);
    CHECK_EQUAL(core.updates, 1);

    // the program ends with the screen open
    show(make_cheats_screen());
    press(KEY_A);
    ui_stop();
    CHECK_EQUAL(core.updates, 2);
}

// Thousands of cheats, as the largest games of a full database have.
void test_large()
{
    constexpr int COUNT = 6000, EACH = 40;
    ui_stop(); // the last one is still for the core of the last test
    core = FakeCore();
    for (int i = 0; i < COUNT; i++) {
        if (i % EACH == 0)
            core.folders.push_back({ "Folder " + std::to_string(i / EACH) });
        core.cheats.push_back({ std::string(i % 2 ? chinese : japanese) + " " + std::to_string(i),
                                i % 7 ? "" : std::string(chinese) + " " + japanese, i / EACH });
    }
    test_start(640, 480);
    show(make_cheats_screen());
    CHECK(core.names < 200); // two frames of what is visible
    auto shown = [](int i) { return on_screen(std::string(i % 2 ? chinese : japanese) + " " + std::to_string(i)); };
    CHECK(shown(0));
    core.names = 0;
    press(KEY_DOWN);
    CHECK(core.names < 100);
    for (int i = 2; i < 100; i++) {
        press(KEY_DOWN);
        CHECK(shown(i));
    }
    for (int i = 98; i >= 0; i--) {
        press(KEY_UP);
        CHECK(shown(i));
    }
    CHECK(on_screen("FOLDER 0"));
    core.names = 0;
    int pages = 0;
    for (; pages < COUNT && !shown(COUNT - 1); pages++)
        press(KEY_RIGHT);
    CHECK(shown(COUNT - 1) && pages < COUNT / 3);
    CHECK(core.names < 60 * pages);
    press(KEY_A);
    CHECK(core.cheats[COUNT - 1].enabled);
    // a finger moves it without the cursor
    finger(SDL_FINGERDOWN, 300, 200);
    frame();
    finger(SDL_FINGERMOTION, 300, 400);
    frame();
    finger(SDL_FINGERUP, 300, 400);
    frame();
    CHECK(!shown(COUNT - 1) && core.cheats[COUNT - 1].enabled);
    press(KEY_UP);
    CHECK(shown(COUNT - 2));
}

void test_custom()
{
    ui_stop(); // the last one is still for the core of the last test
    core = FakeCore();
    test_start(640, 480);
    show(make_cheats_screen());
    CHECK(has(tr(STR_cheats_no_cheats_in_the_database_for_this_game)));
    press(KEY_A); // nothing is there
    press(KEY_R1);
    CHECK(has(tr(STR_cheats_add_your_own_cheats_with_the_button)));

    press(KEY_A);
    CHECK(on_screen(tr(STR_cheats_new_custom_code)));
    press(KEY_A);
    enter_text("Gold");
    press(KEY_DOWN);
    press(KEY_A);
    enter_text("0200abcd 1 12000000 zz");
    CHECK(on_screen("0200ABCD 00000001") && on_screen("12000000 zz"));
    tap_row(tr(STR_common_save));
    CHECK(on_screen(tr(STR_cheats_invalid_code_format_8_hex_digit_pairs)));
    CHECK(core.customs.empty());
    // the wrong line is entered again
    tap_text("12000000 zz");
    press_times(67, 2);
    enter_text("5");
    CHECK(on_screen("12000000 00000005"));
    CHECK(!on_screen(tr(STR_cheats_invalid_code_format_8_hex_digit_pairs)));
    core.add_result = 1;
    tap_row(tr(STR_common_save));
    CHECK(on_screen(tr(STR_cheats_couldn_t_add_the_cheat)));
    core.add_result = 2;
    tap_row(tr(STR_common_save));
    CHECK(on_screen(tr(STR_cheats_couldn_t_save_the_cheat)));
    core.add_result = 0;
    tap_row(tr(STR_common_save));
    CHECK_EQUAL(core.customs.size(), 1u);
    CHECK_EQUAL(core.customs.at(0).name, "Gold");
    CHECK(core.customs[0].codes == std::vector<int32_t>({ 0x0200abcd, 1, 0x12000000, 5 }) && !core.customs[0].enabled);
    CHECK(on_screen("Gold") && on_screen(trn(PLURAL_cheats_lines_of_code, 2, 2)));

    // the same code again
    find_row(tr(STR_cheats_add_cheat));
    tap_row(tr(STR_cheats_add_cheat));
    tap_row(tr(STR_cheats_code_xxxxxxxx_yyyyyyyy));
    enter_text("0200ABCD 00000001 12000000 5");
    tap_row(tr(STR_common_save));
    CHECK(on_screen(tr(STR_cheats_that_cheat_already_exists)));
    // an empty line goes
    tap_text("12000000 00000005");
    press_times(67, 17);
    enter_text("");
    CHECK(!on_screen("12000000 00000005"));
    tap_row(tr(STR_cheats_enable_cheat));
    tap_row(tr(STR_common_save));
    CHECK_EQUAL(core.customs.size(), 2u);
    CHECK(core.customs.at(1).enabled && core.customs[1].name.empty());
    CHECK(on_screen(tr(STR_cheats_unnamed_cheat)) && on_screen(trf(STR_common_active, 1)));

    // with the pad: on and off, edit, delete
    press_times(KEY_UP, 5);
    press(KEY_Y);
    CHECK(core.customs[0].enabled);
    press(KEY_Y);
    CHECK(!core.customs[0].enabled);
    press(KEY_A);
    CHECK(on_screen(tr(STR_cheats_edit_cheat)) && on_screen("0200ABCD 00000001"));
    press(KEY_A); // begins at the switch
    press(KEY_B);
    CHECK(!core.customs[0].enabled); // not saved
    press(KEY_A);
    press(KEY_A);
    press(KEY_DOWN);
    press(KEY_A);
    CHECK(core.customs[0].enabled);
    // the code of one that is there cannot change
    press(KEY_A);
    tap_text("0200ABCD 00000001");
    CHECK(on_screen(tr(STR_cheats_edit_cheat)) && !on_screen(tr(STR_common_ok)));
    tap_row(tr(STR_common_delete));
    CHECK_EQUAL(core.customs.size(), 1u);
    CHECK(core.customs.at(0).name.empty());
    press(KEY_L1);
    CHECK(has(tr(STR_cheats_no_cheats_in_the_database_for_this_game)));
    press(KEY_B);
    CHECK_EQUAL(core.updates, 0);
}

void test_sizes()
{
    small_database();
    core.cheats[0].note = std::string(400, 'n') + " " + chinese;
    core.cheats[3].name = std::string(300, 'W');
    core.folders[2].name = std::string(200, 'f');
    core.customs = { { std::string(80, 'M'), { 1, 2 }, true }, { "", std::vector<int32_t>(60, 7), false } };
    static const struct { int width, height; } sizes[] = { { 320, 240 }, { 480, 320 }, { 720, 720 }, { 480, 640 },
                                                           { 1920, 1080 } };
    for (const auto &size : sizes) {
        test_start(size.width, size.height);
        show(make_cheats_screen());
        all_texts();
        press(KEY_R1);
        all_texts();
        press_times(KEY_UP, 5);
        press(KEY_DOWN);
        press(KEY_A);
        all_texts();
    }
}

}

void test_cheats()
{
    test_codes();
    test_names();
    test_database();
    test_large();
    test_custom();
    test_sizes();
}
