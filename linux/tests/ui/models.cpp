// The models without a screen: models FIXTURES FOLDER
//
// The fixtures are what Android writes for the app's settings, made by hand
// from its serializer and the order of its hash map; no file of a device.
#include <algorithm>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>

#include <sys/stat.h>
#include <unistd.h>

#include "check.h"
#include "model/control_layout.h"
#include "model/keymap.h"
#include "model/menu_cursor.h"
#include "model/profiles.h"
#include "model/settings.h"

namespace files = std::filesystem;
static std::string fixtures, work;

static std::string read(const std::string &path)
{
    std::ifstream file(path, std::ios::binary);
    return file ? std::string(std::istreambuf_iterator<char>(file), {}) : "(none)";
}

static void write(const std::string &path, const std::string &text) { std::ofstream(path, std::ios::binary) << text; }

// an empty folder with these fixtures
static std::string folder(const std::string &name, std::initializer_list<const char *> with = {})
{
    std::string path = work + "/" + name;
    files::remove_all(path);
    files::create_directories(path);
    for (const char *file : with)
        files::copy_file(fixtures + "/" + file, path + "/" + file);
    return path;
}

static size_t file_count(const std::string &path)
{
    return static_cast<size_t>(std::distance(files::directory_iterator(path), files::directory_iterator()));
}

static void test_floats()
{
    static const struct {
        float value;
        const char *text;
    } floats[] = {
        { 0, "0.0" }, { -0.0f, "-0.0" }, { 1, "1.0" }, { -1, "-1.0" }, { 10, "10.0" }, { 100.5f, "100.5" },
        { 0.45f, "0.45" }, { 1.6f, "1.6" }, { 0.05f, "0.05" }, { 0.1f, "0.1" }, { 1 / 3.0f, "0.33333334" },
        { -0.033333335f, "-0.033333335" }, { 0.001f, "0.001" }, { 0.0001f, "1.0E-4" }, { 0.00025f, "2.5E-4" },
        { 9999999, "9999999.0" }, { 1e7f, "1.0E7" }, { 1.5e10f, "1.5E10" }, { 1.0000001f, "1.0000001" },
        { INFINITY, "Infinity" }, { -INFINITY, "-Infinity" }, { NAN, "NaN" },
    };
    for (const auto &f : floats)
        CHECK_EQUAL(java_float(f.value), f.text);
}

static void test_files()
{
    // each file comes back byte for byte
    size_t count = 0;
    const std::string place = folder("files");
    for (const auto &entry : files::directory_iterator(fixtures)) {
        PrefsFile file;
        const std::string path = entry.path().string(), copy = place + "/" + entry.path().filename().string();
        CHECK(file.load(path));
        CHECK(file.save(copy));
        CHECK_EQUAL(read(copy), read(path));
        count++;
    }
    CHECK_EQUAL(count, 6);
    CHECK_EQUAL(file_count(place), 6); // no temporary file is left

    PrefsFile file;
    CHECK(!file.load(place + "/missing.xml"));
    file.put_int("number", -5);
    file.put_long("long", 1766361600000);
    file.put_float("float", 0.5f);
    file.put_boolean("yes", true);
    file.put_string("text", "a\n\"b\" <c> & \xe3\x83\x9d");
    file.put_set("set", { "one", "<two>" });
    file.put_set("none", {});
    const std::string text = "<?xml version='1.0' encoding='utf-8' standalone='yes' ?>\n<map>\n"
        "    <int name=\"number\" value=\"-5\" />\n    <long name=\"long\" value=\"1766361600000\" />\n"
        "    <float name=\"float\" value=\"0.5\" />\n    <boolean name=\"yes\" value=\"true\" />\n"
        "    <string name=\"text\">a&#10;&quot;b&quot; &lt;c&gt; &amp; \xe3\x83\x9d</string>\n"
        "    <set name=\"set\">\n        <string>one</string>\n        <string>&lt;two&gt;</string>\n    </set>\n"
        "    <set name=\"none\" />\n</map>\n";
    CHECK_EQUAL(file.text(), text);
    CHECK(file.save(place + "/new.xml") && file.load(place + "/new.xml"));
    CHECK_EQUAL(file.text(), text);
    CHECK_EQUAL(file.get_int("number", 0), -5);
    CHECK_EQUAL(file.get_int("long", 7), 7); // another type
    CHECK_EQUAL(file.get_string("text", ""), "a\n\"b\" <c> & \xe3\x83\x9d");
    CHECK_EQUAL(file.get_set("set").size(), 2);
    CHECK_EQUAL(file.get_set("text").size(), 0);
    // a change stays in its place, also of another type
    file.put_string("number", "x");
    file.remove("long");
    file.remove("missing");
    CHECK(file.text().find("<string name=\"number\">x</string>\n    <float") != std::string::npos);

    // a damaged file counts as empty and is replaced
    write(place + "/new.xml", "<map><int name=");
    CHECK(!file.load(place + "/new.xml"));
    CHECK_EQUAL(file.text(), read(fixtures + "/empty.xml"));

    // modes, and a file that cannot be written: the old one stays
    CHECK(write_file(place + "/secret", "token", 0600));
    struct stat info = {};
    CHECK(stat((place + "/secret").c_str(), &info) == 0 && (info.st_mode & 0777) == 0600);
    CHECK(write_file(place + "/deep/er/file", "x"));
    files::create_directory(place + "/new.xml.new"); // in the way of the temporary file
    write(place + "/new.xml", "old");
    CHECK(!file.save(place + "/new.xml"));
    CHECK_EQUAL(read(place + "/new.xml"), "old");
}

static void test_settings()
{
    // read and written without a change: the same bytes, with what is no setting
    std::string place = folder("settings", { "seedless_config.xml" });
    const std::string global = place + "/seedless_config.xml", game = place + "/pg_109562223.xml";
    static config_t config;
    config_load(&config, place.c_str(), "smoke");
    CHECK_EQUAL(config.global.volume, 1);
    CHECK_EQUAL(config.has_per_game, 0);
    CHECK_EQUAL(config_save(&config, 0, &config.current), 0);
    CHECK_EQUAL(read(global), read(fixtures + "/seedless_config.xml"));

    // one change is one line
    settings_t settings = config.current;
    settings.volume = 7;
    CHECK_EQUAL(config_save(&config, 0, &settings), 0);
    std::string want = read(fixtures + "/seedless_config.xml");
    const std::string line = "<int name=\"_Volume\" value=\"";
    want.replace(want.find(line + "1") + line.size(), 1, "7");
    CHECK_EQUAL(read(global), want);
    CHECK_EQUAL(config.current.volume, 7);

    // the game's own file has the differences only
    settings = config.current;
    settings.volume = 3;
    settings.swap_screens = !settings.swap_screens;
    settings_set_nickname(&settings, "");
    CHECK_EQUAL(config_save(&config, 1, &settings), 0);
    CHECK_EQUAL(read(game), "<?xml version='1.0' encoding='utf-8' standalone='yes' ?>\n<map>\n"
                            "    <int name=\"_Volume\" value=\"3\" />\n    <string name=\"_FirmwareNick\"></string>\n"
                            "    <boolean name=\"_ScreenSwap\" value=\"false\" />\n"
                            "    <boolean name=\"_HasPerGame\" value=\"true\" />\n</map>\n");
    CHECK_EQUAL(read(global), want);
    CHECK_EQUAL(config.has_per_game, 1);
    CHECK_EQUAL(config.global.volume, 7);

    // the global ones do not change a game that has its own
    settings = config.global;
    settings.volume = 9;
    CHECK_EQUAL(config_save(&config, 0, &settings), 0);
    CHECK_EQUAL(config.current.volume, 3);
    static config_t again;
    config_load(&again, place.c_str(), "smoke");
    CHECK(settings_equal(again.current, config.current) && settings_equal(again.global, config.global));
    CHECK(!settings_equal(again.current, again.global));

    CHECK_EQUAL(config_clear_per_game(&config), 0);
    CHECK_EQUAL(read(game), read(fixtures + "/empty.xml"));
    CHECK_EQUAL(config.current.volume, 9);
    config_load(&again, place.c_str(), "smoke");
    CHECK_EQUAL(again.has_per_game, 0);

    // without a file: all settings are written, and read again
    place = folder("no-settings");
    config_load(&config, place.c_str(), "smoke");
    CHECK_EQUAL(config_save(&config, 0, &config.current), 0);
    PrefsFile file, android;
    CHECK(file.load(place + "/seedless_config.xml") && android.load(fixtures + "/seedless_config.xml"));
    android.remove("_FfwdAtStart");
    CHECK_EQUAL(std::ranges::count(file.text(), '\n'), std::ranges::count(android.text(), '\n'));
    CHECK_EQUAL(file.get_string("_FirmwareNick", ""), "Dra Sapph");
    CHECK_EQUAL(file.get_float("_ControllerAlpha", 0), 0.45f);

    // a folder that cannot be made: the settings count all the same
    write(place + "/file", "");
    config_load(&config, (place + "/file/prefs").c_str(), "smoke");
    settings = config.current;
    settings.volume = 2;
    CHECK_EQUAL(config_save(&config, 0, &settings), -1);
    CHECK_EQUAL(config.current.volume, 2);

    settings_set_dynamic_resolution(settings, true);
    settings_set_frameskip(settings, 2);
    CHECK_EQUAL(settings.dynamic_resolution, 0);
    settings_set_dynamic_resolution(settings, true);
    CHECK_EQUAL(settings.frameskip_type, 0);

    // ten UTF-16 units; half of a pair is not kept
    char name[NICKNAME_BYTES];
    settings_set_nickname(&settings, "123456789\xf0\x9f\x8e\xae");
    settings_nickname(&settings, name);
    CHECK(settings.nickname_units <= NDS_NICKNAME_UNITS && strncmp(name, "123456789", 9) == 0);
    settings_set_nickname(&settings, "12345678\xf0\x9f\x8e\xae");
    settings_nickname(&settings, name);
    CHECK_EQUAL(name, "12345678\xf0\x9f\x8e\xae");
}

static void test_keymap()
{
    std::string place = folder("keymap", { "keymap.xml" });
    KeyMap map;
    map.load(place);
    CHECK_EQUAL(map.profile(), 1);
    CHECK_EQUAL(map.key(4), 97);
    CHECK_EQUAL(map.key(5), 96);
    CHECK_EQUAL(map.key(0), NO_KEY);
    CHECK_EQUAL(map.key(6), 99); // the default
    CHECK_EQUAL(map.special(1), 105);
    CHECK_EQUAL(map.special(2), NO_KEY); // it is of profile 0
    CHECK_EQUAL(map.device(1), "Xbox \"One\" pad");
    CHECK(map.save());
    CHECK_EQUAL(read(place + "/keymap.xml"), read(fixtures + "/keymap.xml"));

    // a code leaves the key it had, which gets its default
    map.set_key(8, 97);
    CHECK_EQUAL(map.key(8), 97);
    CHECK_EQUAL(map.key(4), 96);
    // and a DS key goes before a function
    map.set_special(3, 97);
    CHECK_EQUAL(map.key(8), 102);
    map.set_special(4, 97);
    CHECK_EQUAL(map.special(3), NO_KEY);
    CHECK(map.save());
    static config_t config;
    config_load(&config, place.c_str(), "smoke");
    CHECK_EQUAL(config.keys.special[4], 97);
    CHECK_EQUAL(config.keys.ds[8], 102);
    map.clear_key(6);
    map.clear_special(4);
    CHECK_EQUAL(map.key(6), NO_KEY);
    CHECK_EQUAL(map.special(4), NO_KEY);
    // the touch pointer has no key of its own, and can have one
    CHECK_EQUAL(map.special(SPECIAL_PEN), NO_KEY);
    map.set_special(SPECIAL_PEN, 106);
    CHECK_EQUAL(map.special(SPECIAL_PEN), 106);
    CHECK(map.save());
    config_load(&config, place.c_str(), "smoke");
    CHECK_EQUAL(config.keys.special[SPECIAL_PEN], 106);
    map.clear_special(SPECIAL_PEN);
    CHECK(map.save());
    config_load(&config, place.c_str(), "smoke");
    CHECK_EQUAL(map.special(SPECIAL_PEN), NO_KEY);
    CHECK_EQUAL(config.keys.special[SPECIAL_PEN], NO_KEY);
    map.set_profile(0);
    CHECK_EQUAL(map.key(4), 97);
    CHECK_EQUAL(map.key(6), 99);
    map.set_profile(9);
    CHECK_EQUAL(map.profile(), 2);

    // the DS keys of an old version do not count, the functions do
    write(place + "/keymap.xml", "<map><int name=\"k_4\" value=\"30\" /><int name=\"s_1\" value=\"136\" />"
                                 "<int name=\"p2_k_1\" value=\"31\" /></map>");
    map.load(place);
    CHECK_EQUAL(map.key(4), 96);
    CHECK_EQUAL(map.special(1), 136);
    map.set_profile(2);
    CHECK_EQUAL(map.key(1), 20);
    CHECK(map.save());
    CHECK_EQUAL(read(place + "/keymap.xml"), "<?xml version='1.0' encoding='utf-8' standalone='yes' ?>\n<map>\n"
                                             "    <int name=\"s_1\" value=\"136\" />\n"
                                             "    <int name=\"_KeyMapVer\" value=\"2\" />\n"
                                             "    <int name=\"_KeyMapId\" value=\"2\" />\n</map>\n");

    int seen = 0;
    for (int key : keymap_order)
        seen |= 1 << key;
    CHECK_EQUAL(seen, 0xfff);
    CHECK_EQUAL(key_code_name(96), "BUTTON_A");
    CHECK_EQUAL(key_code_name(29), "A");
    CHECK_EQUAL(key_code_name(16), "9");
    CHECK_EQUAL(key_code_name(142), "F12");
    CHECK_EQUAL(key_code_name(900), "900");
    CHECK_EQUAL(key_code_name(NO_KEY), "");
    for (int key = 0; key < SDL_NUM_SCANCODES; key++) {
        int code = input_key_code(static_cast<SDL_Scancode>(key));
        CHECK(code == 0 || key_code_name(code) != std::to_string(code) || (code >= 7 && code <= 16));
    }
}

static void test_layout()
{
    std::string place = folder("layout", { "ctrl_layout.xml" });
    ControlLayout layout;
    layout.load(place, 0);
    CHECK_EQUAL(layout.controls[1].y, -0.5f);
    CHECK_EQUAL(layout.controls[1].scale, 1.3f);
    CHECK_EQUAL(layout.bottom.x, -0.125f);
    CHECK_EQUAL(layout.hidden.count("btn_x"), 1);
    CHECK_EQUAL(layout.background, "content://media/picker/0/7");
    CHECK(layout.save(place, 0));
    CHECK_EQUAL(read(place + "/ctrl_layout.xml"), read(fixtures + "/ctrl_layout.xml"));
    layout.hidden.clear();
    layout.top.scale = 2;
    CHECK(layout.save(place, 0));
    layout.load(place, 0);
    CHECK(layout.hidden.empty() && layout.top.scale == 2);

    // each layout has places of its own, 3 those of 0; the controls are the same
    static config_t config;
    for (int number : { 1, 2, 4 }) {
        layout.load(place, number);
        CHECK(layout.top.scale == 1 && layout.top.x == 0 && layout.bottom.scale == 1 && layout.bottom.y == 0);
        CHECK_EQUAL(layout.controls[1].scale, 1.3f);
        layout.top.scale = 0.5f + static_cast<float>(number) / 16;
        layout.bottom.x = 0.25f;
        CHECK(layout.save(place, number));
    }
    for (int number : { 0, 1, 2, 3, 4 }) {
        const float want = number % 3 == 0 ? 2 : 0.5f + static_cast<float>(number) / 16;
        layout.load(place, number);
        CHECK_EQUAL(layout.top.scale, want);
        CHECK_EQUAL(layout.bottom.x, number % 3 == 0 ? -0.125f : 0.25f);
        write(place + "/seedless_config.xml", "<map><int name=\"_DefaultLayout\" value=\"" + std::to_string(number) + "\" /></map>");
        config_load(&config, place.c_str(), "smoke");
        CHECK_EQUAL(config.top.scale, want);
        CHECK_EQUAL(config.bottom.x, layout.bottom.x);
    }
    CHECK(read(place + "/ctrl_layout.xml").find("name=\"screen_scale\" value=\"2.0\"") != std::string::npos);
    CHECK(layout.reset(place));
    CHECK_EQUAL(read(place + "/ctrl_layout.xml"), read(fixtures + "/empty.xml"));

    // one place for both screens, of an old version
    write(place + "/ctrl_layout.xml", "<map><float name=\"screen_scale\" value=\"0.5\" />"
                                      "<float name=\"bot_scale\" value=\"0.75\" /></map>");
    layout.load(place, 1); // which was in one layout only
    CHECK_EQUAL(layout.top.scale, 1);
    layout.load(place, 0);
    CHECK_EQUAL(layout.top.scale, 0.5f);
    CHECK_EQUAL(layout.bottom.scale, 0.75f);
    CHECK_EQUAL(layout.controls[0].scale, 1);
}

static void test_profiles()
{
    std::string place = folder("profiles", { "profiles.xml" });
    Profiles profiles;
    profiles.load(place);
    CHECK_EQUAL(profiles.current(), "Kid's games");
    CHECK_EQUAL(profiles.suffix(), "__-1895179405");
    CHECK_EQUAL(profiles.user_folder(), "p-1895179405");
    CHECK(profiles.save());
    CHECK_EQUAL(read(place + "/profiles.xml"), read(fixtures + "/profiles.xml"));
    auto names = [&] {
        std::string all;
        for (const std::string &name : profiles.list())
            all += name + "|";
        return all;
    };
    CHECK_EQUAL(names(), "Default|adults|Kid's games|\xe3\x83\x9d\xe3\x82\xb1\xe3\x83\x83\xe3\x83\x88|");
    profiles.create("  Bea ");
    CHECK_EQUAL(profiles.current(), "Bea");
    profiles.create(" ");
    CHECK_EQUAL(names(), "Default|adults|Bea|Kid's games|\xe3\x83\x9d\xe3\x82\xb1\xe3\x83\x83\xe3\x83\x88|");
    profiles.select("adults");
    profiles.remove("Bea");
    CHECK_EQUAL(profiles.current(), "adults");
    profiles.remove("adults");
    CHECK_EQUAL(profiles.current(), "Default");
    CHECK_EQUAL(profiles.suffix(), "");
    profiles.remove("Default");
    profiles.load(work + "/nothing");
    CHECK_EQUAL(names(), "Default|");
}

static void test_cursor()
{
    MenuCursor cursor;
    CHECK_EQUAL(cursor.key(KEY_DOWN), MenuCursor::NONE);
    CHECK_EQUAL(cursor.key(KEY_A), MenuCursor::NONE); // nothing is there
    CHECK_EQUAL(cursor.key(KEY_B), MenuCursor::CANCEL);

    // 8 items in 3 columns; the moves are the app's, which stop at the ends
    cursor.set_items(8, 3);
    static const int moves[][2] = {
        { KEY_LEFT, 0 }, { KEY_UP, 0 }, { KEY_RIGHT, 1 }, { KEY_DOWN, 4 }, { KEY_DOWN, 7 }, { KEY_DOWN, 7 },
        { KEY_UP, 4 }, { KEY_RIGHT, 5 }, { KEY_RIGHT, 6 }, { KEY_LEFT, 5 }, { KEY_DOWN, 7 }, { KEY_RIGHT, 7 },
    };
    for (const auto &move : moves) {
        int before = cursor.index;
        CHECK_EQUAL(cursor.key(move[0]), move[1] == before ? MenuCursor::NONE : MenuCursor::MOVED);
        CHECK_EQUAL(cursor.index, move[1]);
    }
    cursor.set_items(3);
    CHECK_EQUAL(cursor.index, 2);
    cursor.set_items(0);
    CHECK_EQUAL(cursor.index, 0);
    cursor.set_items(3);

    static const struct {
        int code;
        MenuCursor::Result result;
    } keys[] = {
        { KEY_A, MenuCursor::ACCEPT }, { KEY_ENTER, MenuCursor::ACCEPT }, { KEY_CENTER, MenuCursor::ACCEPT },
        { KEY_NUMPAD_ENTER, MenuCursor::ACCEPT }, { KEY_B, MenuCursor::CANCEL }, { KEY_BACK, MenuCursor::CANCEL },
        { KEY_ESCAPE, MenuCursor::CANCEL }, { KEY_L1, MenuCursor::TAB_BACK }, { KEY_R1, MenuCursor::TAB_ON },
        { KEY_PAGE_UP, MenuCursor::TAB_BACK }, { KEY_PAGE_DOWN, MenuCursor::TAB_ON }, { KEY_X, MenuCursor::NONE },
        { KEY_Y, MenuCursor::NONE }, { KEY_START, MenuCursor::NONE }, { KEY_SELECT, MenuCursor::NONE },
    };
    for (const auto &key : keys)
        CHECK_EQUAL(cursor.key(key.code), key.result);
    // where a pad has them: the right button is the "A" that the menus name
    static const struct {
        const char *element;
        int key;
    } letters[] = { { "b", KEY_A }, { "a", KEY_B }, { "y", KEY_X }, { "x", KEY_Y } };
    for (const auto &letter : letters)
        for (size_t i = 0; i < input_element_count; i++)
            if (std::string(input_elements[i].name) == letter.element)
                CHECK_EQUAL(input_elements[i].code, letter.key);

    // the stick presses once each time it goes out
    StickKeys stick;
    CHECK_EQUAL(stick.move(0.4f, 0), 0);
    CHECK_EQUAL(stick.move(0.6f, 0.55f), static_cast<int>(KEY_RIGHT));
    CHECK_EQUAL(stick.move(1, 0.55f), 0);
    CHECK_EQUAL(stick.held(), static_cast<int>(KEY_RIGHT));
    CHECK_EQUAL(stick.move(0.6f, 0.7f), static_cast<int>(KEY_DOWN));
    CHECK_EQUAL(stick.move(0, 0), 0);
    CHECK_EQUAL(stick.held(), 0);
    CHECK_EQUAL(stick.move(0, -1), static_cast<int>(KEY_UP));
    CHECK_EQUAL(stick.move(-1, 0), static_cast<int>(KEY_LEFT));
}

int main(int argc, char **argv)
{
    if (argc != 3)
        return 2;
    fixtures = argv[1];
    work = argv[2];
    test_floats();
    test_files();
    test_settings();
    test_keymap();
    test_layout();
    test_profiles();
    test_cursor();
    return check_result("models");
}
