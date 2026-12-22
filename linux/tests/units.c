/* Tests of the settings, input, saves and data files: units FOLDER
 * The folder is emptied first. */
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "seedless.h"
#include "ui.h"

static int failures;
static char root[1024];
static int menus;

#define CHECK(condition) do { \
    if (!(condition)) { \
        failures++; \
        fprintf(stderr, "FAILED: %s:%d: %s\n", __FILE__, __LINE__, #condition); \
    } \
} while (0)
#define CHECK_TEXT(have, want) check_text(__LINE__, have, want)
#define CHECK_NUMBER(have, want) check_number(__LINE__, #have, (long long)(have), (long long)(want))

static void check_text(int line, const char *have, const char *want)
{
    if (strcmp(have, want) != 0) {
        failures++;
        fprintf(stderr, "FAILED: %s:%d: \"%s\", wanted \"%s\"\n", __FILE__, line, have, want);
    }
}

static void check_number(int line, const char *what, long long have, long long want)
{
    if (have != want) {
        failures++;
        fprintf(stderr, "FAILED: %s:%d: %s is %lld (0x%llx), wanted %lld (0x%llx)\n", __FILE__, line, what,
                have, have, want, want);
    }
}

void ui_open(void)
{
    menus++;
}

/* what a screen gets while it has the pads and keyboards */
static int ui_codes[32], ui_count;
static float ui_x, ui_y;

void ui_key(int code, int pressed)
{
    if (ui_count < 32)
        ui_codes[ui_count++] = pressed ? code : -code;
}

void ui_stick(float x, float y)
{
    ui_x = x;
    ui_y = y;
}

/* the path of `name` in the test's folder, one of a few that stay valid */
static const char *at(const char *name)
{
    static char paths[8][2048];
    static unsigned next;
    char *path = paths[next++ % 8];
    snprintf(path, sizeof paths[0], "%s/%s", root, name);
    return path;
}

static void put(const char *name, const char *text)
{
    char folder[2048];
    snprintf(folder, sizeof folder, "%s", at(name));
    *strrchr(folder, '/') = 0;
    make_folders(folder);
    FILE *file = fopen(at(name), "wb");
    if (file == NULL || fwrite(text, 1, strlen(text), file) != strlen(text) || fclose(file) != 0) {
        perror(at(name));
        exit(1);
    }
}

static const char *get(const char *path)
{
    static char text[256];
    FILE *file = fopen(path, "rb");
    if (file == NULL)
        return "(none)";
    size_t length = fread(text, 1, sizeof text - 1, file);
    text[length] = 0;
    fclose(file);
    return text;
}

/* --- settings --- */

#define XML "<?xml version='1.0' encoding='utf-8' standalone='yes' ?>\n"

static void test_prefs(void)
{
    prefs_t prefs;

    put("a.xml", XML "<!-- <map> -->\n<map>\n"
        "    <int name=\"int\" value=\"-12\" />\n"
        "    <long name=\"long\" value=\"1766361600000\" />\n"
        "    <float name=\"float\" value=\"-0.125\" />\n"
        "    <boolean name=\"yes\" value=\"true\" />\n"
        "    <boolean value='false' name='no'/>\n"
        "    <string name=\"text\">a &lt;b&gt; &amp;amp; &quot;c&quot; &#10;&#x41;</string>\n"
        "    <string name=\"pad\">&#55356;&#57262; pad</string>\n"
        "    <string name=\"empty\"></string>\n"
        "    <string name=\"none\" />\n"
        "    <set name=\"set\">\n        <string>int</string>\n        <string>a &amp; b</string>\n"
        "        <string></string>\n    </set>\n    <set name=\"no set\" />\n"
        "    <string name=\"a &gt; b\">x>y</string>\n"
        "    <int name=\"int\" value=\"13\" />\n"
        "</map>\n");
    CHECK(prefs_load(&prefs, at("a.xml")) == 0);
    CHECK_NUMBER(prefs_int(&prefs, "int", 0), 13);
    CHECK_NUMBER(prefs_long(&prefs, "long", 0), 1766361600000);
    CHECK_NUMBER(prefs_int(&prefs, "long", 5), 5);
    CHECK(prefs_float(&prefs, "float", 0) == -0.125f);
    CHECK_NUMBER(prefs_boolean(&prefs, "yes", 0), 1);
    CHECK_NUMBER(prefs_boolean(&prefs, "no", 1), 0);
    CHECK_TEXT(prefs_string(&prefs, "text", ""), "a <b> &amp; \"c\" \nA");
    CHECK_TEXT(prefs_string(&prefs, "pad", ""), "\xf0\x9f\x8e\xae pad");
    CHECK_TEXT(prefs_string(&prefs, "empty", "x"), "");
    CHECK_TEXT(prefs_string(&prefs, "none", "x"), "");
    CHECK_TEXT(prefs_string(&prefs, "a > b", ""), "x>y");
    /* a value of another type, and one that is not there */
    CHECK_NUMBER(prefs_int(&prefs, "yes", 7), 7);
    CHECK_NUMBER(prefs_boolean(&prefs, "int", 1), 1);
    CHECK_TEXT(prefs_string(&prefs, "int", "x"), "x");
    CHECK_NUMBER(prefs_int(&prefs, "missing", 7), 7);
    CHECK_TEXT(prefs_string(&prefs, "set", "x"), "x");
    int sets = 0;
    for (size_t i = 0; i < prefs.count; i++) {
        const pref_t *item = &prefs.items[i];
        if (item->type != PREF_SET)
            continue;
        sets++;
        if (strcmp(item->name, "set") == 0) {
            CHECK_NUMBER(item->count, 3);
            CHECK(memcmp(item->value, "int\0a & b\0", 11) == 0);
        } else {
            CHECK_TEXT(item->name, "no set");
            CHECK_NUMBER(item->count, 0);
        }
    }
    CHECK_NUMBER(sets, 2);
    prefs_free(&prefs);

    CHECK(prefs_load(&prefs, at("missing.xml")) != 0);
    CHECK_NUMBER(prefs_int(&prefs, "int", 7), 7);
    prefs_free(&prefs);

    static const char *const damaged[] = {
        "", "<", "<map", "<map>", XML "<map><int name=\"int\" value=\"1\" />", "<int name=\"int\" value=\"1\" />",
        "<map><string name=\"a\">b</map>", "<map><int name=\"int value=1/></map>", "text",
    };
    for (size_t i = 0; i < sizeof damaged / sizeof *damaged; i++) {
        put("damaged.xml", damaged[i]);
        CHECK(prefs_load(&prefs, at("damaged.xml")) != 0);
        CHECK_NUMBER(prefs_int(&prefs, "int", 7), 7);
        prefs_free(&prefs);
    }
    put("empty.xml", XML "<map />\n");
    CHECK(prefs_load(&prefs, at("empty.xml")) == 0);
    prefs_free(&prefs);
}

static void test_names(void)
{
    CHECK_NUMBER(java_hash(""), 0);
    CHECK_NUMBER(java_hash("hello"), 99162322);
    CHECK_NUMBER(java_hash("Default"), -1085510111);
    CHECK_NUMBER(java_hash("Kid's games"), -1895179405);
    CHECK_NUMBER(java_hash("\xe3\x83\x9d\xe3\x82\xb1\xe3\x83\x83\xe3\x83\x88"), 385033945);
    CHECK_NUMBER(java_hash("\xf0\x9f\x8e\xae pad"), 1296466533);
    /* text that is not UTF-8 must not run past its end */
    java_hash("\xe3");
    java_hash("\xf0\x9f");
    java_hash("\xff");
}

/* DsSettings.pack()'s bits for its defaults, on four processors */
#define DEFAULT_BITS (4ull | 1ull << 5 | 3ull << 8 | 2ull << 12 | 3ull << 16 | 2ull << 32 | 1ull << 37 | 1ull << 43 \
                      | 0x80000000ull | 0x8000000ull | 0x4000000ull | 0x2000000ull | 0x20000000000ull \
                      | 0x40000000000ull)

static void test_settings(void)
{
    settings_t settings;
    prefs_t prefs;

    settings_defaults(&settings);
    CHECK_NUMBER(settings_pack(&settings, 0, 3), DEFAULT_BITS);
    CHECK_NUMBER(settings_pack(&settings, 1, 3), DEFAULT_BITS | 0x20000000ull);
    CHECK_NUMBER(settings_firmware(&settings), 1 | 6 << 16 | 6 << 24);
    CHECK_NUMBER(settings.nickname_units, 9);
    CHECK_NUMBER(settings.nickname[8], 'h');
    CHECK_NUMBER(settings_scale(&settings), 2);
    CHECK_NUMBER(settings_autosave_seconds(&settings), 0);

    /* each switch alone, against the value in the app's code */
    static const struct {
        const char *name;
        uint64_t bit;
    } switches[] = {
        { "_FrameskipSafe", 0x800000000000 }, { "_Hires3D", 0x20000000000 }, { "_GlUse16Bit", 0x800000 },
        { "_DisableEdgeMarking", 0x10000000000 }, { "_FixMainEngineScreen", 0x800000000 },
        { "_Threaded3D", 0x10000000 }, { "_Blend", 0x2000000000000 }, { "_SoundEnabled", 0x80000000 },
        { "_MicEnabled", 0x4000000 }, { "_RtcSystemTime", 0x8000000000 }, { "_ShowFPS", 0x40000000 },
        { "_CheatsEnabled", 0x8000000 }, { "_LuaEnabled", 0x40000000000 }, { "_RawSavFormat", 0x4000000000000 },
        { "_BackupInSavestates", 0x2000000 }, { "_IgnoreGamecardLimit", 0x1000000 }, { "_AutoTrim", 0x1000000000 },
        { "_PreloadRoms", 0x1000000000000 },
    };
    for (size_t i = 0; i < sizeof switches / sizeof *switches; i++) {
        char text[256];
        snprintf(text, sizeof text, "<map><boolean name=\"%s\" value=\"%s\" /></map>", switches[i].name,
                 DEFAULT_BITS & switches[i].bit ? "false" : "true");
        put("switch.xml", text);
        CHECK(prefs_load(&prefs, at("switch.xml")) == 0);
        settings_defaults(&settings);
        settings_read(&settings, &prefs);
        prefs_free(&prefs);
        CHECK_NUMBER(settings_pack(&settings, 0, 3), DEFAULT_BITS ^ switches[i].bit);
    }

    put("numbers.xml", "<map><int name=\"_FrameskipType\" value=\"1\" /><int name=\"_FrameskipValue\" value=\"2\" />"
        "<int name=\"_AudioLatency\" value=\"1\" /><int name=\"_FfwdSpeed\" value=\"5\" />"
        "<int name=\"_AutoFireSpeed\" value=\"4\" /><int name=\"_MicLevel\" value=\"2\" />"
        "<int name=\"_Slot2Type\" value=\"3\" /><int name=\"_InternalRes\" value=\"4\" />"
        "<int name=\"_AutosaveMode\" value=\"3\" /><boolean name=\"_DynamicRes\" value=\"true\" />"
        "<string name=\"_FirmwareNick\">Kris &amp; the others</string>"
        "<string name=\"_CurrentFx\">sharp_bilinear</string></map>");
    CHECK(prefs_load(&prefs, at("numbers.xml")) == 0);
    settings_defaults(&settings);
    settings_read(&settings, &prefs);
    prefs_free(&prefs);
    uint64_t bits = settings_pack(&settings, 0, 8);
    CHECK_NUMBER(bits & 0xffff, 2 | 2 << 5 | 1 << 8 | 5 << 12);
    CHECK_NUMBER(bits >> 16 & 15, 8);
    CHECK_NUMBER(bits >> 32 & 7, 4);
    CHECK_NUMBER(bits >> 37 & 3, 2);
    CHECK_NUMBER(bits >> 43 & 15, 3);
    CHECK_NUMBER(settings_scale(&settings), 3);
    CHECK_NUMBER(settings_autosave_seconds(&settings), 900);
    CHECK_NUMBER(settings.nickname_units, 10);
    CHECK_NUMBER(settings.dynamic_resolution, 0);
    CHECK_TEXT(settings.filter, "sharp_bilinear");

    static const int threads[][2] = { { 1, 1 }, { 2, 2 }, { 3, 2 }, { 4, 3 }, { 5, 4 }, { 6, 8 }, { 8, 8 } };
    for (size_t i = 0; i < sizeof threads / sizeof *threads; i++)
        CHECK_NUMBER(settings_threads(threads[i][0]), threads[i][1]);
}

static void test_profiles(void)
{
    static config_t config;

    config_load(&config, at("nothing"), "smoke");
    CHECK_TEXT(config.user_folder, "");
    CHECK_NUMBER(config.current.volume, 10);
    CHECK_NUMBER(config.keys.ds[4], 96);
    CHECK(config.top.scale == 1 && config.bottom.scale == 1);

    put("prefs/seedless_config.xml", "<map><int name=\"_Volume\" value=\"5\" />"
        "<int name=\"_SaveLocation\" value=\"1\" /></map>");
    put("prefs/pg_109562223.xml", "<map><boolean name=\"_HasPerGame\" value=\"true\" />"
        "<int name=\"_FfwdSpeed\" value=\"3\" /><int name=\"_SaveLocation\" value=\"2\" /></map>");
    config_load(&config, at("prefs"), "smoke");
    CHECK_NUMBER(config.current.volume, 5);
    CHECK_NUMBER(config.current.fast_forward_speed, 3);
    CHECK_NUMBER(config.global.fast_forward_speed, 2);
    CHECK_NUMBER(config.global.save_location, 1);
    config_load(&config, at("prefs"), "other");
    CHECK_NUMBER(config.current.fast_forward_speed, 2);

    put("prefs/pg_109562223.xml", "<map><boolean name=\"_HasPerGame\" value=\"false\" />"
        "<int name=\"_FfwdSpeed\" value=\"3\" /></map>");
    config_load(&config, at("prefs"), "smoke");
    CHECK_NUMBER(config.current.fast_forward_speed, 2);

    put("prefs/profiles.xml", "<map><string name=\"_current\">Kids</string></map>");
    put("prefs/seedless_config__2338445.xml", "<map><int name=\"_Volume\" value=\"3\" />"
        "<boolean name=\"_FfwdAtStart\" value=\"true\" /></map>");
    put("prefs/pg__2338445_109562223.xml", "<map><boolean name=\"_HasPerGame\" value=\"true\" />"
        "<int name=\"_Volume\" value=\"2\" /></map>");
    config_load(&config, at("prefs"), "smoke");
    CHECK_TEXT(config.user_folder, "p2338445");
    CHECK_NUMBER(config.global.volume, 3);
    CHECK_NUMBER(config.current.volume, 2);
    CHECK_NUMBER(config.fast_forward, 1);
}

/* --- input --- */

static const char *element_names[] = { "a", "b", "x", "y", "leftshoulder", "rightshoulder", "lefttrigger",
                                       "righttrigger", "leftstick", "rightstick", "start", "back", "guide",
                                       "dpup", "dpdown", "dpleft", "dpright" };
static const int element_codes[] = { 96, 97, 99, 100, 102, 103, 104, 105, 106, 107, 108, 109, 110, 19, 20, 21, 22 };

static void read_keymap(keymap_t *map, const char *text)
{
    prefs_t prefs;
    put("keymap.xml", text);
    CHECK(prefs_load(&prefs, at("keymap.xml")) == 0);
    keymap_read(map, &prefs);
    prefs_free(&prefs);
}

static void test_keymap(void)
{
    keymap_t map;

    /* kSeedlessSdlKeys of Thimsy's Button Map */
    CHECK_NUMBER(input_element_count, 17);
    for (size_t i = 0; i < 17; i++) {
        CHECK_TEXT(input_elements[i].name, element_names[i]);
        CHECK_NUMBER(input_elements[i].code, element_codes[i]);
    }
    CHECK_NUMBER(input_elements[2].code, 99);  /* x, the left button */
    CHECK_NUMBER(input_elements[3].code, 100); /* y, the top one */

    CHECK_NUMBER(input_key_code(SDL_SCANCODE_F1), 131);
    CHECK_NUMBER(input_key_code(SDL_SCANCODE_F2), 132);
    CHECK_NUMBER(input_key_code(SDL_SCANCODE_F4), 134);
    CHECK_NUMBER(input_key_code(SDL_SCANCODE_F6), 136);
    CHECK_NUMBER(input_key_code(SDL_SCANCODE_F12), 142);
    CHECK_NUMBER(input_key_code(SDL_SCANCODE_A), 29);
    CHECK_NUMBER(input_key_code(SDL_SCANCODE_Z), 54);
    CHECK_NUMBER(input_key_code(SDL_SCANCODE_0), 7);
    CHECK_NUMBER(input_key_code(SDL_SCANCODE_9), 16);
    CHECK_NUMBER(input_key_code(SDL_SCANCODE_UP), 19);
    CHECK_NUMBER(input_key_code(SDL_SCANCODE_RIGHT), 22);

    /* Thimsy's shared hotkeys, in a file that never had DS keys */
    read_keymap(&map, "<map><int name=\"s_1\" value=\"136\" /><int name=\"s_2\" value=\"132\" />"
                "<int name=\"s_3\" value=\"134\" /><int name=\"k_4\" value=\"97\" /></map>");
    CHECK_NUMBER(map.special[SPECIAL_FAST_FORWARD], 136);
    CHECK_NUMBER(map.special[SPECIAL_QUICK_SAVE], 132);
    CHECK_NUMBER(map.special[SPECIAL_QUICK_LOAD], 134);
    CHECK_NUMBER(map.special[SPECIAL_SWAP_SCREENS], -1);
    CHECK_NUMBER(map.ds[4], 96); /* k_4 is from an old version */

    read_keymap(&map, "<map><int name=\"_KeyMapVer\" value=\"2\" /><int name=\"k_4\" value=\"97\" />"
                "<int name=\"k_5\" value=\"96\" /><int name=\"k_0\" value=\"97\" />"
                "<int name=\"s_1\" value=\"96\" /><int name=\"s_2\" value=\"104\" />"
                "<int name=\"s_3\" value=\"104\" /></map>");
    CHECK_NUMBER(map.ds[4], 97);
    CHECK_NUMBER(map.ds[5], 96);
    CHECK_NUMBER(map.ds[0], -1);
    CHECK_NUMBER(map.special[1], -1);
    CHECK_NUMBER(map.special[2], 104);
    CHECK_NUMBER(map.special[3], -1);

    read_keymap(&map, "<map><int name=\"_KeyMapVer\" value=\"2\" /><int name=\"_KeyMapId\" value=\"1\" />"
                "<int name=\"k_4\" value=\"97\" /><int name=\"p1_k_6\" value=\"100\" />"
                "<int name=\"p1_k_7\" value=\"99\" /><int name=\"p1_s_4\" value=\"107\" /></map>");
    CHECK_NUMBER(map.ds[4], 96);
    CHECK_NUMBER(map.ds[6], 100);
    CHECK_NUMBER(map.ds[7], 99);
    CHECK_NUMBER(map.special[4], 107);
}

static int specials[SPECIAL_KEYS * 2];

static void on_special(void *user, int function, int pressed)
{
    CHECK(user == specials);
    specials[function * 2 + (pressed != 0)]++;
}

static input_t input;
static const screens_t screens = { .top = { 0, 0, 640, 240 }, .bottom = { 320, 240, 320, 240 } };

static uint32_t keys_now(void)
{
    SDL_Event event;
    nds_input_t state;
    SDL_PumpEvents();
    SDL_JoystickUpdate();
    while (SDL_PollEvent(&event))
        input_event(&input, &event, &screens, 640, 480);
    input_state(&input, &state);
    return state.keys;
}

static int attach_pad(void)
{
    int device = SDL_JoystickAttachVirtual(SDL_JOYSTICK_TYPE_GAMECONTROLLER, SDL_CONTROLLER_AXIS_MAX,
                                           SDL_CONTROLLER_BUTTON_MAX, 0);
    CHECK(device >= 0);
    return device;
}

static void rest(SDL_Joystick *pad)
{
    for (int axis = 0; axis < SDL_CONTROLLER_AXIS_MAX; axis++)
        SDL_JoystickSetVirtualAxis(pad, axis, axis >= SDL_CONTROLLER_AXIS_TRIGGERLEFT ? SDL_JOYSTICK_AXIS_MIN : 0);
    for (int button = 0; button < SDL_CONTROLLER_BUTTON_MAX; button++)
        SDL_JoystickSetVirtualButton(pad, button, 0);
}

static void test_pads(void)
{
    /* the DS key each button presses by default, as bits of nds_input_t */
    static const struct {
        int button;
        uint32_t keys;
    } buttons[] = {
        { SDL_CONTROLLER_BUTTON_A, 1 << 4 }, { SDL_CONTROLLER_BUTTON_B, 1 << 5 },
        { SDL_CONTROLLER_BUTTON_X, 1 << 6 }, { SDL_CONTROLLER_BUTTON_Y, 1 << 7 },
        { SDL_CONTROLLER_BUTTON_LEFTSHOULDER, 1 << 8 }, { SDL_CONTROLLER_BUTTON_RIGHTSHOULDER, 1 << 9 },
        { SDL_CONTROLLER_BUTTON_START, 1 << 10 }, { SDL_CONTROLLER_BUTTON_BACK, 1 << 11 },
        { SDL_CONTROLLER_BUTTON_DPAD_UP, 1 << 0 }, { SDL_CONTROLLER_BUTTON_DPAD_DOWN, 1 << 1 },
        { SDL_CONTROLLER_BUTTON_DPAD_LEFT, 1 << 2 }, { SDL_CONTROLLER_BUTTON_DPAD_RIGHT, 1 << 3 },
        { SDL_CONTROLLER_BUTTON_LEFTSTICK, 0 }, { SDL_CONTROLLER_BUTTON_RIGHTSTICK, 0 },
    };
    keymap_t map;
    prefs_t none = { 0 };
    nds_input_t state;

    keymap_read(&map, &none);
    map.special[SPECIAL_FAST_FORWARD] = 104;    /* the left trigger */
    map.special[SPECIAL_SWAP_SCREENS] = 107;    /* the right stick's button */
    map.special[SPECIAL_MICROPHONE_NOISE] = 106; /* the left stick's */
    memset(specials, 0, sizeof specials);

    /* no pad */
    input_init(&input, &map, 1, on_special, specials);
    input_open_pads(&input);
    CHECK_NUMBER(keys_now(), 0);

    /* one that comes while the game runs */
    int device = attach_pad();
    SDL_Joystick *pad = SDL_JoystickOpen(device);
    CHECK(pad != NULL && SDL_IsGameController(device));
    rest(pad);
    CHECK_NUMBER(keys_now(), 0);
    CHECK(input.pads[0].controller != NULL);
    for (size_t i = 0; i < sizeof buttons / sizeof *buttons; i++) {
        SDL_JoystickSetVirtualButton(pad, buttons[i].button, 1);
        CHECK_NUMBER(keys_now(), buttons[i].keys);
        SDL_JoystickSetVirtualButton(pad, buttons[i].button, 0);
        CHECK_NUMBER(keys_now(), 0);
    }
    CHECK_NUMBER(specials[SPECIAL_SWAP_SCREENS * 2 + 1], 1);
    CHECK_NUMBER(specials[SPECIAL_SWAP_SCREENS * 2], 1);

    menus = 0;
    SDL_JoystickSetVirtualButton(pad, SDL_CONTROLLER_BUTTON_GUIDE, 1);
    keys_now();
    SDL_JoystickSetVirtualButton(pad, SDL_CONTROLLER_BUTTON_GUIDE, 0);
    keys_now();
    CHECK_NUMBER(menus, 1);

    /* the stick, and the D-pad before it */
    SDL_JoystickSetVirtualAxis(pad, SDL_CONTROLLER_AXIS_LEFTX, -20000);
    SDL_JoystickSetVirtualAxis(pad, SDL_CONTROLLER_AXIS_LEFTY, 20000);
    CHECK_NUMBER(keys_now(), 1 << 2 | 1 << 1);
    SDL_JoystickSetVirtualButton(pad, SDL_CONTROLLER_BUTTON_DPAD_UP, 1);
    CHECK_NUMBER(keys_now(), 1 << 0);
    SDL_JoystickSetVirtualButton(pad, SDL_CONTROLLER_BUTTON_DPAD_UP, 0);
    SDL_JoystickSetVirtualAxis(pad, SDL_CONTROLLER_AXIS_LEFTX, 16000);
    SDL_JoystickSetVirtualAxis(pad, SDL_CONTROLLER_AXIS_LEFTY, 0);
    CHECK_NUMBER(keys_now(), 0);

    /* _AnalogTriggers on: what they are bound to, else L and R */
    SDL_JoystickSetVirtualAxis(pad, SDL_CONTROLLER_AXIS_TRIGGERLEFT, 32767);
    CHECK_NUMBER(keys_now(), 0);
    CHECK_NUMBER(specials[SPECIAL_FAST_FORWARD * 2 + 1], 1);
    SDL_JoystickSetVirtualAxis(pad, SDL_CONTROLLER_AXIS_TRIGGERLEFT, -20000);
    SDL_JoystickSetVirtualAxis(pad, SDL_CONTROLLER_AXIS_TRIGGERRIGHT, 10000);
    CHECK_NUMBER(keys_now(), 1 << 9);
    CHECK_NUMBER(specials[SPECIAL_FAST_FORWARD * 2], 1);
    map.ds[4] = 105;
    CHECK_NUMBER(keys_now(), 1 << 4);
    map.ds[4] = 96;
    map.special[SPECIAL_FAST_FORWARD] = -1;
    rest(pad);
    CHECK_NUMBER(keys_now(), 0);
    SDL_JoystickSetVirtualAxis(pad, SDL_CONTROLLER_AXIS_TRIGGERLEFT, 32767);
    CHECK_NUMBER(keys_now(), 1 << 8);
    map.special[SPECIAL_FAST_FORWARD] = 104;
    rest(pad);
    CHECK_NUMBER(keys_now(), 0);

    /* two pads press together */
    int second_device = attach_pad();
    SDL_Joystick *second = SDL_JoystickOpen(second_device);
    rest(second);
    keys_now();
    SDL_JoystickSetVirtualButton(pad, SDL_CONTROLLER_BUTTON_A, 1);
    SDL_JoystickSetVirtualButton(second, SDL_CONTROLLER_BUTTON_B, 1);
    CHECK_NUMBER(keys_now(), 1 << 4 | 1 << 5);

    /* rapid fire for the keys that are held, and off again */
    input_rapid_fire(&input, 0);
    input_state(&input, &state);
    CHECK_NUMBER(state.keys_mask, 1 << 4 | 1 << 5);
    input_rapid_fire(&input, 0);
    input_state(&input, &state);
    CHECK_NUMBER(state.keys_mask, 0);
    /* with a key of the touch controls; Start does not fire */
    input_rapid_fire(&input, 1 << 7 | 1 << 10);
    input_state(&input, &state);
    CHECK_NUMBER(state.keys_mask, 1 << 4 | 1 << 5 | 1 << 7);
    input_rapid_fire(&input, 1 << 7);
    input_state(&input, &state);
    CHECK_NUMBER(state.keys_mask, 0);

    /* one goes with buttons held: the noise ends with it, nothing is toggled */
    SDL_JoystickSetVirtualButton(second, SDL_CONTROLLER_BUTTON_LEFTSTICK, 1);
    SDL_JoystickSetVirtualButton(second, SDL_CONTROLLER_BUTTON_RIGHTSTICK, 1);
    keys_now();
    memset(specials, 0, sizeof specials);
    SDL_JoystickClose(second);
    SDL_JoystickDetachVirtual(second_device);
    CHECK_NUMBER(keys_now(), 1 << 4);
    CHECK_NUMBER(specials[SPECIAL_MICROPHONE_NOISE * 2], 1);
    CHECK_NUMBER(specials[SPECIAL_SWAP_SCREENS * 2], 0);
    input_close(&input);

    /* _AnalogTriggers off: keys of their own, past half */
    rest(pad);
    keys_now();
    memset(specials, 0, sizeof specials);
    map.ds[9] = 105;
    input_init(&input, &map, 0, on_special, specials);
    input_open_pads(&input);
    SDL_JoystickSetVirtualAxis(pad, SDL_CONTROLLER_AXIS_TRIGGERLEFT, -2000);
    SDL_JoystickSetVirtualAxis(pad, SDL_CONTROLLER_AXIS_TRIGGERRIGHT, -2000);
    CHECK_NUMBER(keys_now(), 0);
    SDL_JoystickSetVirtualAxis(pad, SDL_CONTROLLER_AXIS_TRIGGERLEFT, 2000);
    SDL_JoystickSetVirtualAxis(pad, SDL_CONTROLLER_AXIS_TRIGGERRIGHT, 2000);
    CHECK_NUMBER(keys_now(), 1 << 9);
    CHECK_NUMBER(specials[SPECIAL_FAST_FORWARD * 2 + 1], 1);
    CHECK_NUMBER(specials[SPECIAL_FAST_FORWARD * 2], 0);
    rest(pad);
    CHECK_NUMBER(keys_now(), 0);
    CHECK_NUMBER(specials[SPECIAL_FAST_FORWARD * 2], 1);
    input_rumble(&input, 1);
    input_rumble(&input, 0);

    /* the last one goes, one comes again */
    SDL_JoystickSetVirtualButton(pad, SDL_CONTROLLER_BUTTON_RIGHTSTICK, 1);
    keys_now();
    SDL_JoystickClose(pad);
    SDL_JoystickDetachVirtual(0);
    CHECK_NUMBER(keys_now(), 0);
    CHECK(input.pads[0].controller == NULL);
    CHECK_NUMBER(specials[SPECIAL_SWAP_SCREENS * 2], 0);
    device = attach_pad();
    pad = SDL_JoystickOpen(device);
    rest(pad);
    keys_now();
    SDL_JoystickSetVirtualButton(pad, SDL_CONTROLLER_BUTTON_START, 1);
    CHECK_NUMBER(keys_now(), 1 << 10);
    input_close(&input);
    SDL_JoystickClose(pad);
    SDL_JoystickDetachVirtual(0);
}

static void key(SDL_Scancode code, int pressed, int repeat)
{
    SDL_Event event = { .key = {
        .type = pressed ? SDL_KEYDOWN : SDL_KEYUP,
        .state = pressed ? SDL_PRESSED : SDL_RELEASED,
        .repeat = (Uint8)repeat,
        .keysym.scancode = code,
    } };
    input_event(&input, &event, &screens, 640, 480);
}

static void finger(Uint32 type, SDL_FingerID id, float x, float y)
{
    SDL_Event event = { .tfinger = { .type = type, .fingerId = id, .x = x / 640, .y = y / 480 } };
    input_event(&input, &event, &screens, 640, 480);
}

static void test_keys_and_touch(void)
{
    keymap_t map;
    prefs_t none = { 0 };
    nds_input_t state;

    keymap_read(&map, &none);
    map.special[SPECIAL_QUICK_SAVE] = 132;
    memset(specials, 0, sizeof specials);
    input_init(&input, &map, 1, on_special, specials);

    key(SDL_SCANCODE_F2, 1, 0);
    key(SDL_SCANCODE_F2, 1, 1);
    CHECK_NUMBER(specials[SPECIAL_QUICK_SAVE * 2 + 1], 1);
    CHECK_NUMBER(specials[SPECIAL_QUICK_SAVE * 2], 0);
    key(SDL_SCANCODE_F2, 0, 0);
    CHECK_NUMBER(specials[SPECIAL_QUICK_SAVE * 2], 1);
    key(SDL_SCANCODE_UP, 1, 0);
    input_state(&input, &state);
    CHECK_NUMBER(state.keys, 1);
    key(SDL_SCANCODE_UP, 0, 0);
    input_state(&input, &state);
    CHECK_NUMBER(state.keys, 0);
    menus = 0;
    key(SDL_SCANCODE_AC_BACK, 1, 0);
    key(SDL_SCANCODE_AC_BACK, 0, 0);
    CHECK_NUMBER(menus, 1);

    finger(SDL_FINGERDOWN, 1, 100, 100);    /* the top screen */
    input_state(&input, &state);
    CHECK_NUMBER(state.touch_down, 0);
    finger(SDL_FINGERMOTION, 1, 480, 360);
    input_state(&input, &state);
    CHECK_NUMBER(state.touch_down, 1);
    CHECK_NUMBER(state.touch_x, 127);
    CHECK_NUMBER(state.touch_y, 95);
    finger(SDL_FINGERDOWN, 2, 330, 250);    /* a second finger */
    finger(SDL_FINGERMOTION, 1, 639.9f, 479.9f);
    input_state(&input, &state);
    CHECK_NUMBER(state.touch_x, 254);
    CHECK_NUMBER(state.touch_y, 190);
    finger(SDL_FINGERMOTION, 1, 100, 360);  /* out to the left */
    input_state(&input, &state);
    CHECK_NUMBER(state.touch_down, 1);
    CHECK_NUMBER(state.touch_x, 254);
    finger(SDL_FINGERUP, 2, 330, 250);
    input_state(&input, &state);
    CHECK_NUMBER(state.touch_down, 1);
    finger(SDL_FINGERUP, 1, 100, 360);
    input_state(&input, &state);
    CHECK_NUMBER(state.touch_down, 0);
    input_close(&input);
}

static uint32_t held_keys(void)
{
    nds_input_t state;
    input_state(&input, &state);
    return state.keys | (uint32_t)state.touch_down << 31;
}

/* A screen opens with keys held and closes with others held. */
static void test_capture(void)
{
    keymap_t map;
    prefs_t none = { 0 };

    keymap_read(&map, &none);
    map.special[SPECIAL_MICROPHONE_NOISE] = 29;  /* the key A */
    map.special[SPECIAL_QUICK_SAVE] = 132;       /* F2 */
    memset(specials, 0, sizeof specials);
    int device = attach_pad();
    SDL_Joystick *pad = SDL_JoystickOpen(device);
    rest(pad);
    input_init(&input, &map, 1, on_special, specials);
    input_open_pads(&input);
    keys_now();

    key(SDL_SCANCODE_UP, 1, 0);
    key(SDL_SCANCODE_A, 1, 0);
    key(SDL_SCANCODE_F2, 1, 0);
    finger(SDL_FINGERDOWN, 1, 480, 360);
    SDL_JoystickSetVirtualButton(pad, SDL_CONTROLLER_BUTTON_A, 1);
    CHECK_NUMBER(keys_now(), 1 << 0 | 1 << 4);
    CHECK_NUMBER(held_keys(), 1u << 31 | 1 << 0 | 1 << 4);
    CHECK_NUMBER(specials[SPECIAL_MICROPHONE_NOISE * 2 + 1], 1);

    ui_count = 0;
    input_capture(&input, 1);
    CHECK_NUMBER(held_keys(), 0);
    CHECK_NUMBER(specials[SPECIAL_MICROPHONE_NOISE * 2], 1);    /* it does not go on in the menu */
    CHECK_NUMBER(ui_count, 0);

    /* everything goes to the screen, by position, the triggers too */
    key(SDL_SCANCODE_UP, 0, 0);
    key(SDL_SCANCODE_A, 0, 0);
    key(SDL_SCANCODE_F2, 0, 0);
    key(SDL_SCANCODE_ESCAPE, 1, 0);
    key(SDL_SCANCODE_ESCAPE, 1, 1);
    SDL_JoystickSetVirtualButton(pad, SDL_CONTROLLER_BUTTON_A, 0);
    keys_now();
    SDL_JoystickSetVirtualButton(pad, SDL_CONTROLLER_BUTTON_X, 1);
    keys_now();
    SDL_JoystickSetVirtualAxis(pad, SDL_CONTROLLER_AXIS_TRIGGERRIGHT, 32767);
    keys_now();
    SDL_JoystickSetVirtualAxis(pad, SDL_CONTROLLER_AXIS_LEFTY, 32767);
    keys_now();
    static const int want[] = { -19, -29, -132, 111, -96, 99, 105 };
    CHECK_NUMBER(ui_count, 7);
    for (int i = 0; i < 7; i++)
        CHECK_NUMBER(ui_codes[i], want[i]);
    CHECK(ui_x == 0 && ui_y == 1);
    CHECK_NUMBER(specials[SPECIAL_QUICK_SAVE * 2], 0);          /* pressed for the game, let go in the menu */
    CHECK_NUMBER(specials[SPECIAL_MICROPHONE_NOISE * 2], 1);

    /* It closes: what is held does nothing until it is pressed again. */
    key(SDL_SCANCODE_DOWN, 1, 0);
    menus = 0;
    input_capture(&input, 0);
    CHECK_NUMBER(keys_now(), 0);
    key(SDL_SCANCODE_ESCAPE, 0, 0);
    key(SDL_SCANCODE_DOWN, 0, 0);
    CHECK_NUMBER(menus, 0);
    rest(pad);
    CHECK_NUMBER(keys_now(), 0);
    SDL_JoystickSetVirtualButton(pad, SDL_CONTROLLER_BUTTON_X, 1);
    SDL_JoystickSetVirtualAxis(pad, SDL_CONTROLLER_AXIS_TRIGGERRIGHT, 32767);
    SDL_JoystickSetVirtualAxis(pad, SDL_CONTROLLER_AXIS_LEFTY, 32767);
    key(SDL_SCANCODE_UP, 1, 0);
    CHECK_NUMBER(keys_now(), 1 << 0 | 1 << 1 | 1 << 6 | 1 << 9);
    rest(pad);
    key(SDL_SCANCODE_UP, 0, 0);
    CHECK_NUMBER(keys_now(), 0);

    /* a finger that is down is the game's no more when it was for the Quick Menu */
    finger(SDL_FINGERDOWN, 1, 480, 360);
    CHECK_NUMBER(held_keys(), 1u << 31);
    input_forget_touch(&input);
    CHECK_NUMBER(held_keys(), 0);
    finger(SDL_FINGERMOTION, 1, 490, 360);
    CHECK_NUMBER(held_keys(), 0);
    finger(SDL_FINGERUP, 1, 490, 360);

    /* a stick that is held as a screen opens moves nothing there until it has rested */
    int second_device = attach_pad();
    SDL_Joystick *second = SDL_JoystickOpen(second_device);
    rest(second);
    SDL_JoystickSetVirtualAxis(pad, SDL_CONTROLLER_AXIS_LEFTY, 32767);
    CHECK_NUMBER(keys_now(), 1 << 1);
    input_capture(&input, 1);
    ui_x = ui_y = 9;
    SDL_JoystickSetVirtualAxis(pad, SDL_CONTROLLER_AXIS_LEFTY, 32000);
    keys_now();
    CHECK(ui_x == 0 && ui_y == 0);
    SDL_JoystickSetVirtualAxis(pad, SDL_CONTROLLER_AXIS_LEFTY, 0);
    keys_now();
    SDL_JoystickSetVirtualAxis(pad, SDL_CONTROLLER_AXIS_LEFTY, 32767);
    keys_now();
    CHECK(ui_y == 1);
    /* a second pad that lies there does not let go of it */
    SDL_JoystickSetVirtualAxis(second, SDL_CONTROLLER_AXIS_LEFTX, 900);
    keys_now();
    CHECK(ui_x == 0 && ui_y == 1);
    /* and takes over when the first one goes back, or away */
    SDL_JoystickSetVirtualAxis(second, SDL_CONTROLLER_AXIS_LEFTX, -30000);
    SDL_JoystickSetVirtualAxis(pad, SDL_CONTROLLER_AXIS_LEFTY, 100);
    keys_now();
    CHECK(ui_x < -0.9f && ui_y == 0);
    SDL_JoystickClose(second);
    SDL_JoystickDetachVirtual(second_device);
    keys_now();
    CHECK(ui_x == 0 && ui_y > 0 && ui_y < 0.1f);
    rest(pad);
    keys_now();
    input_capture(&input, 0);

    /* a pad that goes while a screen is open lets go of its keys there */
    input_capture(&input, 1);
    SDL_JoystickSetVirtualButton(pad, SDL_CONTROLLER_BUTTON_DPAD_DOWN, 1);
    keys_now();
    ui_count = 0;
    SDL_JoystickClose(pad);
    SDL_JoystickDetachVirtual(0);
    keys_now();
    CHECK_NUMBER(ui_count, 1);
    CHECK_NUMBER(ui_codes[0], -20);
    input_capture(&input, 0);
    input_close(&input);

    /* A key opens the menu only while it has nothing else to do. */
    map.special[SPECIAL_SWAP_SCREENS] = 111;
    map.ds[4] = 4;
    input_init(&input, &map, 1, on_special, specials);
    menus = 0;
    key(SDL_SCANCODE_ESCAPE, 1, 0);
    key(SDL_SCANCODE_ESCAPE, 0, 0);
    CHECK_NUMBER(specials[SPECIAL_SWAP_SCREENS * 2], 1);
    key(SDL_SCANCODE_AC_BACK, 1, 0);
    CHECK_NUMBER(held_keys(), 1 << 4);
    key(SDL_SCANCODE_AC_BACK, 0, 0);
    CHECK_NUMBER(menus, 0);
    map.special[SPECIAL_SWAP_SCREENS] = -1;
    key(SDL_SCANCODE_ESCAPE, 1, 0);
    CHECK_NUMBER(menus, 1);
    input_close(&input);
}

/* --- saves --- */

static int marked_mount(const char *folder)
{
    char path[2048];
    snprintf(path, sizeof path, "%s/.mounted", folder);
    return access(path, F_OK) == 0;
}

static const char *resolve(const saves_t *saves, const char *name)
{
    static char path[PATH_MAX];
    if (saves_resolve((void *)saves, name, path, sizeof path) != 0)
        return "(none)";
    return path;
}

static void start(saves_t *saves, config_t *config, int location, const char *folder)
{
    memset(config, 0, sizeof *config);
    config->global.save_location = location;
    snprintf(config->global.save_folder, sizeof config->global.save_folder, "%s", folder);
    config->current = config->global;
    config->current.save_location = 1; /* a game's own setting has no say */
    CHECK(saves_init(saves, at("home"), at("storage"), at("roms/game.nds"), config) == 0);
}

static void test_saves(void)
{
    static config_t config;
    static saves_t saves;
    char address[4096], path[PATH_MAX];

    put("roms/game.nds", "rom");
    put("home/config/x", "");

    /* next to the game */
    start(&saves, &config, 0, "");
    CHECK_TEXT(resolve(&saves, "User/backup/game.dsv"), at("roms/game.dsv"));
    CHECK_TEXT(resolve(&saves, "User/savestates/game_8.dss"), at("roms/game_8.dss"));
    CHECK_TEXT(resolve(&saves, "User/savestates/_savestate_temp.dss"), at("roms/_savestate_temp.dss"));
    CHECK_TEXT(resolve(&saves, "User/cheats/game.dsc"), at("home/user/cheats/game.dsc"));
    CHECK_TEXT(resolve(&saves, "User/backup/more/game.dsv"), at("home/user/backup/more/game.dsv"));
    CHECK_TEXT(resolve(&saves, "SeedlessDS/system/nds_bios_arm7.bin"), at("home/system/nds_bios_arm7.bin"));
    CHECK_TEXT(resolve(&saves, "other/file"), "(none)");
    CHECK(access(at("roms/game.dsv"), F_OK) != 0);

    /* the app's own save is taken along once, and never over another */
    put("home/user/backup/game.dsv", "own");
    CHECK_TEXT(get(resolve(&saves, "User/backup/game.dsv")), "own");
    CHECK_TEXT(get(at("roms/game.dsv")), "own");
    put("roms/game.dsv", "newer");
    CHECK_TEXT(get(resolve(&saves, "User/backup/game.dsv")), "newer");
    put("roms/game.dsv", "");
    CHECK_TEXT(get(resolve(&saves, "User/backup/game.dsv")), "own");
    put("roms/game.dsv", "newer");
    put("home/user/backup/game.dsv", "");
    CHECK_TEXT(get(resolve(&saves, "User/backup/game.dsv")), "newer");
    CHECK(access(at("roms/game.dsv.new"), F_OK) != 0);

    if (geteuid() != 0) {
        /* a save that cannot be written: play with a copy */
        chmod(at("roms/game.dsv"), 0444);
        CHECK_TEXT(resolve(&saves, "User/backup/game.dsv"), at("home/user/backup/game.dsv"));
        CHECK_TEXT(get(at("home/user/backup/game.dsv")), "newer");
        put("home/user/backup/game.dsv", "played");
        CHECK_TEXT(get(resolve(&saves, "User/backup/game.dsv")), "played");
        CHECK_TEXT(get(at("roms/game.dsv")), "newer");
        chmod(at("roms/game.dsv"), 0644);

        /* and a folder */
        chmod(at("roms"), 0555);
        start(&saves, &config, 0, "");
        CHECK_TEXT(resolve(&saves, "User/backup/game.dsv"), at("home/user/backup/game.dsv"));
        CHECK_TEXT(get(at("home/user/backup/game.dsv")), "played");
        chmod(at("roms"), 0755);

        /* it can be written again: what was played goes back */
        CHECK_TEXT(resolve(&saves, "User/backup/game.dsv"), at("roms/game.dsv"));
        CHECK_TEXT(get(at("roms/game.dsv")), "played");
        CHECK(access(at("home/user/backup/game.dsv"), F_OK) != 0);
        CHECK(access(at("home/user/backup/game.dsv.from"), F_OK) != 0);

        /* a folder that cannot be written to, with a save and a state, and an
         * older save in the app's folder */
        put("roms/game_8.dss", "state");
        put("home/user/backup/game.dsv", "unrelated");
        chmod(at("roms"), 0555);
        start(&saves, &config, 0, "");
        CHECK_TEXT(get(resolve(&saves, "User/backup/game.dsv")), "played");
        CHECK_TEXT(resolve(&saves, "User/backup/game.dsv"), at("home/user/backup/game.dsv"));
        CHECK_TEXT(get(at("home/user/backup/game.dsv.old")), "unrelated");
        CHECK_TEXT(get(resolve(&saves, "User/savestates/game_8.dss")), "state");
        /* the temporary file is where the slot is */
        CHECK_TEXT(resolve(&saves, "User/savestates/_savestate_temp.dss"),
                   at("home/user/savestates/_savestate_temp.dss"));
        put("home/user/backup/game.dsv", "played more");
        chmod(at("roms"), 0755);

        /* the card's save was changed elsewhere since: it stays, and so does the copy */
        put("roms/game.dsv", "from another device");
        CHECK_TEXT(get(resolve(&saves, "User/backup/game.dsv")), "from another device");
        CHECK_TEXT(get(at("home/user/backup/game.dsv.old")), "played more");
        CHECK(access(at("home/user/backup/game.dsv"), F_OK) != 0);
        CHECK_TEXT(get(resolve(&saves, "User/savestates/game_8.dss")), "state");
        CHECK_TEXT(resolve(&saves, "User/savestates/game_8.dss"), at("roms/game_8.dss"));
    } else {
        printf("units: root writes everywhere, so read-only folders are not tested\n");
    }

    /* a profile has folders of its own */
    memset(&config, 0, sizeof config);
    strcpy(config.user_folder, "p-12");
    CHECK(saves_init(&saves, at("home"), at("storage"), at("roms/game.nds"), &config) == 0);
    CHECK_TEXT(resolve(&saves, "User/backup/game.dsv"), at("roms/p-12/game.dsv"));
    CHECK_TEXT(resolve(&saves, "User/cheats/x"), at("home/user/p-12/cheats/x"));
    CHECK(access(at("roms/p-12"), W_OK) == 0);

    /* the app's folder */
    start(&saves, &config, 1, "");
    CHECK_TEXT(resolve(&saves, "User/backup/game.dsv"), at("home/user/backup/game.dsv"));
    CHECK_TEXT(resolve(&saves, "User/savestates/game_8.dss"), at("home/user/savestates/game_8.dss"));

    /* a folder of the user's */
    saves_is_mounted = marked_mount;
    put("storage/emulated/0/Saves DS/x", "");
    put("storage/1234-ABCD/.mounted", "");
    put("storage/1234-ABCD/saves/x", "");
    put("storage/1234-ABCD/emulator_config/card.json",
        "{\"version\": 1, \"note\": \"\\\"id\\\": [\", \"id\": \"9999-9999\", \"aliases\": [{\"name\": \"x\", "
        "\"id\": \"5678-EF01\"}, {\"id\": \"0000-1111\"}]}\n");
    put("storage/2222-2222/saves/x", ""); /* a card that is not in */
    put("storage/3333-3333/.mounted", "");
    put("storage/3333-3333/emulator_config/card.json", "{\"version\": 2, \"aliases\": [{\"id\": \"4444-4444\"}]}");
#define TREE "content://com.android.externalstorage.documents/tree/"
    static const struct {
        const char *address, *folder;
    } folders[] = {
        { TREE "primary%3ASaves%20DS", "storage/emulated/0/Saves DS" },
        { TREE "primary%3A", "storage/emulated/0" },
        { TREE "primary%3ASaves%20DS/document/primary%3AOther", "storage/emulated/0/Saves DS" },
        { TREE "1234-ABCD%3Asaves", "storage/1234-ABCD/saves" },
        { TREE "1234-ABCD%3A", "storage/1234-ABCD" },
        { TREE "5678-ef01%3Asaves", "storage/1234-ABCD/saves" },
        { TREE "2222-2222%3Asaves", NULL },
        { TREE "9999-9999%3Asaves", NULL },
        { TREE "4444-4444%3Asaves", NULL },
        { TREE "primary%3A..%2F..", NULL },
        { TREE "primary%3Aa%2F.%2Fb", NULL },
        { TREE "primary%3Aa%0Ab", NULL },
        { TREE "primary%3Aa%00b", NULL },
        { TREE "primary%3Aa%2", NULL },
        { TREE "primary%3Aa%zz", NULL },
        { TREE "%3Asaves", NULL },
        { TREE "a%2Fb%3Asaves", NULL },
        { TREE "..%3Asaves", NULL },
        { TREE "primary", NULL },
        { TREE, NULL },
        { "content://com.android.providers.downloads.documents/tree/downloads", NULL },
        { "saves", NULL },
        { "", NULL },
    };
    for (size_t i = 0; i < sizeof folders / sizeof *folders; i++) {
        int found = saves_folder(folders[i].address, at("storage"), path, sizeof path) == 0;
        CHECK_TEXT(found ? path : "(none)", folders[i].folder != NULL ? at(folders[i].folder) : "(none)");
    }
    /* absolute paths */
    CHECK(saves_folder(at("roms"), at("storage"), path, sizeof path) == 0);
    CHECK_TEXT(path, at("roms"));
    CHECK(saves_folder(at("storage/emulated/0/Saves DS"), at("storage"), path, sizeof path) == 0);
    CHECK_TEXT(path, at("storage/emulated/0/Saves DS"));
    CHECK(saves_folder(at("storage/5678-EF01/saves"), at("storage"), path, sizeof path) == 0);
    CHECK_TEXT(path, at("storage/1234-ABCD/saves"));
    CHECK(saves_folder(at("storage/2222-2222/saves"), at("storage"), path, sizeof path) != 0);
    CHECK(saves_folder(at("roms/../home"), at("storage"), path, sizeof path) != 0);

    start(&saves, &config, 2, TREE "1234-ABCD%3Asaves");
    CHECK_TEXT(resolve(&saves, "User/backup/new.dsv"), at("storage/1234-ABCD/saves/new.dsv"));
    snprintf(address, sizeof address, "%s", at("storage/emulated/0/Saves DS"));
    start(&saves, &config, 2, address);
    CHECK_TEXT(resolve(&saves, "User/savestates/new_0.dss"), at("storage/emulated/0/Saves DS/new_0.dss"));
    static const char *const unusable[] = { "", TREE "2222-2222%3Asaves", TREE "primary%3Anot%20there", "/dev/null" };
    for (size_t i = 0; i < sizeof unusable / sizeof *unusable; i++) {
        start(&saves, &config, 2, unusable[i]);
        CHECK_TEXT(resolve(&saves, "User/backup/new.dsv"), at("home/user/backup/new.dsv"));
    }
    CHECK(access(at("storage/emulated/0/not there"), F_OK) != 0);
    CHECK(access(at("storage/2222-2222/saves/new.dsv"), F_OK) != 0);

    /* a copy that fails leaves the old file */
    put("copy", "old");
    CHECK(copy_file(at("missing"), at("copy")) != 0);
    CHECK_TEXT(get(at("copy")), "old");
    CHECK(access(at("copy.new"), F_OK) != 0);
}

/* --- data files --- */

static void put_bios(const char *name, size_t size)
{
    put(name, "x");
    CHECK(truncate(at(name), (off_t)size) == 0);
}

static void test_assets(void)
{
    struct stat info;

    CHECK(assets_install(at("no share"), at("app")) != 0);  /* nothing to start with */
    put("share/game_database.xml", "database");
    put("share/config/LC_default.dat", "cards");
    put("share/shaders/None.dfx", "none");
    put("share/shaders/smaa/area.raw", "area");
    put("share/prefs-version", "111");
    put_bios("share/system/nds_bios_arm7_replacement.bin", 16384);
    CHECK(assets_install(at("share"), at("app")) != 0);     /* one BIOS */
    put_bios("share/system/nds_bios_arm9_replacement.bin", 4096);
    CHECK(assets_install(at("share"), at("app")) == 0);
    CHECK_TEXT(get(at("app/game_database.xml")), "database");
    CHECK_TEXT(get(at("app/config/LC_default.dat")), "cards");
    CHECK_TEXT(get(at("app/shaders/None.dfx")), "none");
    CHECK_TEXT(get(at("app/shaders/smaa/area.raw")), "area");
    CHECK(stat(at("app/system/nds_bios_arm9_replacement.bin"), &info) == 0 && info.st_size == 4096);
    CHECK(access(at("app/savestates"), W_OK) == 0 && access(at("app/user"), W_OK) == 0);
    CHECK(access(at("app/prefs-version"), F_OK) != 0);

    /* a second start */
    put("app/shaders/None.dfx", "the user's");
    put("app/shaders/mine.dfx", "mine");
    put("app/config/LC_default.dat", "CARDS");      /* the same size */
    put("app/game_database.xml", "cut");
    put("app/system/nds_bios_arm7.bin", "own");
    CHECK(assets_install(at("share"), at("app")) == 0);
    CHECK_TEXT(get(at("app/shaders/None.dfx")), "the user's");
    CHECK_TEXT(get(at("app/shaders/mine.dfx")), "mine");
    CHECK_TEXT(get(at("app/config/LC_default.dat")), "CARDS");
    CHECK_TEXT(get(at("app/game_database.xml")), "database");
    CHECK_TEXT(get(at("app/system/nds_bios_arm7.bin")), "own");
}

int main(int argc, char **argv)
{
    char command[2048];

    if (argc != 2 || strchr(argv[1], '\'') != NULL || strlen(argv[1]) < 5)
        return 2;
    snprintf(root, sizeof root, "%s", argv[1]);
    snprintf(command, sizeof command, "rm -rf '%s'", root);
    if (system(command) != 0 || make_folders(root) != 0)
        return 2;

    SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMECONTROLLER) != 0) {
        fprintf(stderr, "SDL: %s\n", SDL_GetError());
        return 1;
    }
    test_prefs();
    test_names();
    test_settings();
    test_profiles();
    test_keymap();
    test_pads();
    test_keys_and_touch();
    test_capture();
    test_saves();
    test_assets();
    SDL_Quit();
    printf("units: %s\n", failures ? "FAILED" : "all right");
    return failures != 0;
}
