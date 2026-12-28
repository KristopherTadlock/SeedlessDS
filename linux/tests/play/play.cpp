// The touch controls, the editor and the presets with the app of
// tests/ui/fake_app.cpp. The places of the controls are worked out by hand from
// ControlsOverlay() of EmulatorScreen.kt. Its argument is a folder for the
// settings files.
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <iterator>

#include <unistd.h>

#include "../../play/controls.h"
#include "model/settings.h"
#include "../ui/harness.h"
#include "widgets.h"

static std::string folder;
static nudge_t top, bottom;     // what the fake app shows
static uint32_t perf_word;
static unsigned page_scale;
static float pen_x, pen_y;
static bool pen_pressed, mouse_seen;

// --- the app, where this test needs more than the fake one ---

extern "C" {
const char *app_prefs_folder(void) { return folder.c_str(); }

const screens_t *app_screens(void)
{
    static screens_t screens;
    layout_screens(&fake.settings, &top, &bottom, fake.width, fake.height, &screens);
    return &screens;
}

void app_layout_changed(void)
{
    ControlLayout layout;
    layout.load(folder, fake.settings.layout);
    top = layout.top;
    bottom = layout.bottom;
    fake.calls.push_back("layout");
    play_changed();
}

void app_preview_layout(const nudge_t *new_top, const nudge_t *new_bottom)
{
    top = *new_top;
    bottom = *new_bottom;
}

int app_pen_place(float *x, float *y, int *pressed)
{
    *x = pen_x;
    *y = pen_y;
    *pressed = pen_pressed;
    return fake.pen || mouse_seen;
}

uint32_t nds_perf_word(nds_t *) { return perf_word; }
unsigned recon_page_scale(void) { return page_scale; }
}

static std::string layout_file() { return folder + "/ctrl_layout.xml"; }

static std::string file_text()
{
    std::ifstream file(layout_file(), std::ios::binary);
    return { std::istreambuf_iterator<char>(file), {} };
}

static void start(int width = 640, int height = 480, bool touch = true)
{
    play_stop();
    test_start(width, height);
    unlink(layout_file().c_str());
    top = bottom = { 1, 0, 0 };
    fake.touch = touch;
    perf_word = UINT32_MAX;
    page_scale = 2;
}

// after the settings of a test are there
static void begin()
{
    play_start();
    fake.turn = play_turn(); // where the harness puts its fingers
}

// A finger for the game, in pixels of the picture before it is turned.
static int touch(Uint32 type, float x, float y, SDL_FingerID id = 1)
{
    const float w = static_cast<float>(fake.width), h = static_cast<float>(fake.height);
    const int turn = play_turn();
    SDL_Event event = {};
    event.type = type;
    event.tfinger.fingerId = id;
    event.tfinger.x = (turn == 90 ? w - y : turn == 180 ? w - x : turn == 270 ? y : x) / w;
    event.tfinger.y = (turn == 90 ? x : turn == 180 ? h - y : turn == 270 ? h - x : y) / h;
    return play_layer.event(&event);
}

static uint32_t bit(int key) { return 1u << key; }

#define CHECK_AREA(area, px, py, pw, ph) do { \
    const Area a_ = area; \
    if (std::fabs(a_.x - (px)) > 0.05f || std::fabs(a_.y - (py)) > 0.05f || std::fabs(a_.w - (pw)) > 0.05f \
        || std::fabs(a_.h - (ph)) > 0.05f) { \
        check_failures++; \
        std::cerr << "FAILED: " << __FILE__ << ":" << __LINE__ << ": " << #area << " is " << a_.x << " " << a_.y << " " \
                  << a_.w << " " << a_.h << "\n"; \
    } \
} while (0)

// --- the places ---

static Controls placed(const settings_t &settings, const ControlLayout &layout, float width, float height,
                       bool main = true, bool editing = false)
{
    Controls controls;
    controls.place(settings, layout, width, height, main, editing);
    return controls;
}

static const Button *find(const Controls &controls, Button::Kind kind, int number)
{
    for (const Button &button : controls.buttons)
        if (button.kind == kind && button.number == number)
            return &button;
    return nullptr;
}

static Area area_of(const Controls &controls, Button::Kind kind, int number)
{
    const Button *button = find(controls, kind, number);
    return button != nullptr ? button->area : Area{ -1, -1, -1, -1 };
}

static void test_places()
{
    settings_t settings;
    settings_defaults(&settings);
    ControlLayout layout;
    // 360 dp high, so a dp is a pixel
    Controls c = placed(settings, layout, 640, 360);
    CHECK_EQUAL(c.dp, 1);
    CHECK_EQUAL(c.buttons.size(), 10u); // L R pad X Y A B Select Start menu
    CHECK_AREA(area_of(c, Button::KEY, DS_L), 12, 12, 64, 44);
    CHECK_AREA(area_of(c, Button::KEY, DS_R), 564, 12, 64, 44);
    CHECK_AREA(area_of(c, Button::DIRECTIONS, 0), 16, 188, 156, 156);
    CHECK_AREA(area_of(c, Button::KEY, DS_X), 512, 176, 56, 56);
    CHECK_AREA(area_of(c, Button::KEY, DS_Y), 456, 232, 56, 56);
    CHECK_AREA(area_of(c, Button::KEY, DS_A), 568, 232, 56, 56);
    CHECK_AREA(area_of(c, Button::KEY, DS_B), 512, 288, 56, 56);
    CHECK_AREA(area_of(c, Button::KEY, DS_SELECT), 216, 306, 96, 34);
    CHECK_AREA(area_of(c, Button::KEY, DS_START), 328, 306, 96, 34);
    CHECK_AREA(area_of(c, Button::MENU, 0), 296, 8, 48, 48);
    CHECK_AREA(c.groups[FACE].area, 440, 160, 200, 200);
    CHECK_AREA(c.groups[MENU_BUTTON].area, 288, 0, 64, 64);

    // a display of 480 lines: 4 pixels for 3 dp
    c = placed(settings, layout, 640, 480);
    CHECK_AREA(area_of(c, Button::KEY, DS_L), 16, 16, 85.333f, 58.667f);
    CHECK_AREA(area_of(c, Button::DIRECTIONS, 0), 21.333f, 250.667f, 208, 208);
    CHECK_AREA(area_of(c, Button::KEY, DS_B), 640 - 72 * 4 / 3.0f - 74.667f, 480 - 16 * 4 / 3.0f - 74.667f, 74.667f, 74.667f);

    // the menu button's places
    static const float places[][2] = { { 296, 8 }, { 296, 304 }, { 8, 156 }, { 584, 156 }, { -1, -1 }, { 296, 8 } };
    for (int i = 0; i < 6; i++) {
        settings.menu_button_pos = i;
        c = placed(settings, layout, 640, 360);
        CHECK_AREA(area_of(c, Button::MENU, 0), places[i][0], places[i][1], i == 4 ? -1 : 48, i == 4 ? -1 : 48);
        CHECK_EQUAL(c.groups[MENU_BUTTON].there, i != 4);
    }
    settings.menu_button_pos = 0;

    // extra buttons: those that are set, in the middle of the right side
    CHECK(!c.groups[EXTRA].there);
    settings.extra_function_1 = SPECIAL_FAST_FORWARD;
    settings.extra_function_3 = SPECIAL_SWAP_SCREENS;
    c = placed(settings, layout, 640, 360);
    CHECK_AREA(area_of(c, Button::FUNCTION, SPECIAL_FAST_FORWARD), 586, 126, 50, 50);
    CHECK_AREA(area_of(c, Button::FUNCTION, SPECIAL_SWAP_SCREENS), 586, 184, 50, 50);

    // moved in dp, and larger around its middle, padding and all
    layout.controls[DPAD] = { 30, -20, 1 };
    layout.controls[LEFT] = { 10, 5, 2 };
    layout.controls[FACE] = { 0, 0, 0.5f };
    c = placed(settings, layout, 640, 360);
    CHECK_AREA(area_of(c, Button::DIRECTIONS, 0), 46, 168, 156, 156);
    CHECK_AREA(area_of(c, Button::KEY, DS_L), 10 + 44 - 64, 5 + 34 - 44, 128, 88);
    CHECK_AREA(area_of(c, Button::KEY, DS_A), 554, 246, 28, 28);
    c = placed(settings, layout, 640, 480);
    CHECK_AREA(area_of(c, Button::DIRECTIONS, 0), 46 * 4 / 3.0f, 480 - 192 * 4 / 3.0f, 208, 208);

    // hidden ones, Start and Select off, and what a pad leaves
    layout.hidden = { "dpad", "menu", "of-a-newer-app" };
    settings.show_start_select = 0;
    c = placed(settings, layout, 640, 360);
    CHECK(find(c, Button::DIRECTIONS, 0) == nullptr && find(c, Button::MENU, 0) == nullptr);
    CHECK(find(c, Button::KEY, DS_START) == nullptr);
    CHECK_EQUAL(c.buttons.size(), 8u);
    c = placed(settings, layout, 640, 360, true, true); // the editor has the hidden ones too
    CHECK(c.groups[DPAD].there && c.groups[MENU_BUTTON].there && !c.groups[START_SELECT].there);
    layout.hidden.clear();
    c = placed(settings, layout, 640, 360, false);
    CHECK_EQUAL(c.buttons.size(), 3u);
    CHECK(c.groups[MENU_BUTTON].there && c.groups[EXTRA].there && !c.groups[FACE].there);
}

static void test_hits()
{
    settings_t settings;
    settings_defaults(&settings);
    const Controls c = placed(settings, ControlLayout(), 640, 360);
    auto hit = [&](float x, float y) {
        const int i = c.at(x, y);
        return i < 0 ? -1 : c.buttons[static_cast<size_t>(i)].kind == Button::KEY ? c.buttons[static_cast<size_t>(i)].number
            : 100 + c.buttons[static_cast<size_t>(i)].kind;
    };
    CHECK_EQUAL(hit(13, 13), DS_L);
    CHECK_EQUAL(hit(75.9f, 55.9f), DS_L);
    CHECK_EQUAL(hit(75, 57), DS_L);     // 44 dp are little: 48 count
    CHECK_EQUAL(hit(75, 59), -1);
    CHECK_EQUAL(hit(230, 300), DS_SELECT);  // 34 dp high, 7 more above it
    CHECK_EQUAL(hit(230, 298), -1);
    CHECK_EQUAL(hit(320, 320), -1);     // between Select and Start
    CHECK_EQUAL(hit(540, 200), DS_X);
    CHECK_EQUAL(hit(540, 260), -1);     // the middle of the four
    CHECK_EQUAL(hit(20, 190), 100 + Button::DIRECTIONS);
    CHECK_EQUAL(hit(320, 30), 100 + Button::MENU);
    CHECK_EQUAL(hit(320, 200), -1);
}

static void test_directions()
{
    const Area pad = { 100, 200, 200, 200 };
    const uint32_t up = bit(DS_UP), down = bit(DS_DOWN), left = bit(DS_LEFT), right = bit(DS_RIGHT);
    static constexpr float C = 0;
    struct { float x, y; uint32_t eight, four; } const cases[] = {
        { C, C, 0, 0 }, { 0.15f, -0.15f, 0, 0 },
        { 0.17f, C, 0, right }, { C, 0.2f, 0, down }, // outside the middle, but not far: only with 4 directions
        { 0.32f, 0.33f, 0, down }, { 0.35f, 0.1f, right, right }, { 0.35f, 0.37f, down | right, down },
        { C, -1, up, up }, { -1, C, left, left }, { -0.9f, -0.5f, up | left, left }, { -0.5f, -0.9f, up | left, up },
        { 3, 0.2f, right, right }, { -4, 5, down | left, down }, // the finger has left it
    };
    for (const auto &c : cases) {
        const float x = pad.x + 100 + c.x * 100, y = pad.y + 100 + c.y * 100;
        CHECK_EQUAL(controls_directions(pad, x, y, false), c.eight);
        CHECK_EQUAL(controls_directions(pad, x, y, true), c.four);
    }
    CHECK_EQUAL(controls_directions({ 0, 0, 0, 0 }, 5, 5, false), 0u);
}

// --- fingers ---

static void test_fingers()
{
    start(640, 360);
    begin();
    CHECK(play_layer.visible());
    CHECK_EQUAL(play_layer.next_ms(), -1);
    CHECK_EQUAL(play_touch_keys(), 0u);

    // three at once: the pad, A and L; and one for the game's own screen
    CHECK(touch(SDL_FINGERDOWN, 94, 200, 1));
    CHECK_EQUAL(play_touch_keys(), bit(DS_UP));
    CHECK(touch(SDL_FINGERDOWN, 590, 260, 2));
    CHECK(touch(SDL_FINGERDOWN, 40, 30, 3));
    CHECK(!touch(SDL_FINGERDOWN, 400, 180, 4));
    CHECK(!touch(SDL_FINGERMOTION, 590, 260, 4)); // over A, but not from there
    CHECK_EQUAL(play_touch_keys(), bit(DS_UP) | bit(DS_A) | bit(DS_L));
    // the thumb rolls to the right, and off the pad
    CHECK(touch(SDL_FINGERMOTION, 170, 200, 1));
    CHECK_EQUAL(play_touch_keys(), bit(DS_UP) | bit(DS_RIGHT) | bit(DS_A) | bit(DS_L));
    CHECK(touch(SDL_FINGERMOTION, 300, 266, 1));
    CHECK_EQUAL(play_touch_keys(), bit(DS_RIGHT) | bit(DS_A) | bit(DS_L));
    CHECK(touch(SDL_FINGERMOTION, 94, 266, 1));
    CHECK_EQUAL(play_touch_keys(), bit(DS_A) | bit(DS_L));
    // off A it is let go of, and coming back does not press it again
    CHECK(touch(SDL_FINGERMOTION, 590, 180, 2));
    CHECK(touch(SDL_FINGERMOTION, 590, 260, 2));
    CHECK_EQUAL(play_touch_keys(), bit(DS_L));
    // two fingers on one button
    CHECK(touch(SDL_FINGERDOWN, 50, 30, 5));
    CHECK(touch(SDL_FINGERUP, 40, 30, 3));
    CHECK_EQUAL(play_touch_keys(), bit(DS_L));
    CHECK(touch(SDL_FINGERUP, 50, 30, 5));
    CHECK_EQUAL(play_touch_keys(), 0u);
    CHECK(!touch(SDL_FINGERUP, 50, 30, 5));
    CHECK(!touch(SDL_FINGERUP, 400, 180, 4));
    CHECK_EQUAL(calls_left(), 0u);

    // a screen opens over them
    CHECK(touch(SDL_FINGERDOWN, 590, 260, 2));
    play_release();
    CHECK_EQUAL(play_touch_keys(), 0u);
    CHECK(!touch(SDL_FINGERMOTION, 590, 262, 2));
    // the same finger again, whose end went to that screen
    CHECK(touch(SDL_FINGERDOWN, 590, 260, 2));
    CHECK(touch(SDL_FINGERDOWN, 540, 200, 2));
    CHECK_EQUAL(play_touch_keys(), bit(DS_X));
    SDL_Event key = {};
    key.type = SDL_KEYDOWN;
    CHECK(!play_layer.event(&key));

    // each key
    static const struct { float x, y; int key; } keys[] = {
        { 40, 30, DS_L }, { 600, 30, DS_R }, { 540, 200, DS_X }, { 480, 260, DS_Y }, { 590, 260, DS_A }, { 540, 310, DS_B },
        { 260, 320, DS_SELECT }, { 380, 320, DS_START }, { 94, 200, DS_UP }, { 94, 330, DS_DOWN }, { 30, 266, DS_LEFT },
        { 160, 266, DS_RIGHT },
    };
    play_release();
    for (const auto &k : keys) {
        CHECK(touch(SDL_FINGERDOWN, k.x, k.y));
        CHECK_EQUAL(play_touch_keys(), bit(k.key));
        CHECK(touch(SDL_FINGERUP, k.x, k.y));
        CHECK_EQUAL(play_touch_keys(), 0u);
    }
}

static void test_functions()
{
    start(640, 360);
    fake.settings.extra_function_1 = SPECIAL_MICROPHONE_NOISE;
    fake.settings.extra_function_2 = SPECIAL_CYCLE_LAYOUTS;
    begin();
    // the middle of the right side: 2 of them from 126 on
    touch(SDL_FINGERDOWN, 610, 150);
    CHECK(called("shortcut 7 1"));
    CHECK_EQUAL(calls_left(), 0u);
    touch(SDL_FINGERUP, 610, 150);
    CHECK(called("shortcut 7 0"));
    touch(SDL_FINGERDOWN, 610, 210);
    CHECK(called("shortcut 8 1"));
    touch(SDL_FINGERMOTION, 500, 210);
    CHECK(called("shortcut 8 0")); // as in the app
    touch(SDL_FINGERUP, 500, 210);
    CHECK_EQUAL(calls_left(), 0u);
    // A menu that opens ends the noise and does nothing else.
    touch(SDL_FINGERDOWN, 610, 150, 1);
    touch(SDL_FINGERDOWN, 610, 210, 2);
    fake.calls.clear();
    play_release();
    CHECK(called("shortcut 7 0"));
    CHECK_EQUAL(calls_left(), 0u);

    // the menu button works as the finger goes up on it
    touch(SDL_FINGERDOWN, 320, 30);
    CHECK(!ui_is_open());
    touch(SDL_FINGERMOTION, 320, 200);
    touch(SDL_FINGERUP, 320, 30);
    CHECK(!ui_is_open());
    touch(SDL_FINGERDOWN, 320, 30);
    touch(SDL_FINGERUP, 322, 32);
    CHECK(ui_is_open());
    ui_close();
}

static void test_shown()
{
    // without a touch screen nothing is there, and nothing asks for frames
    start(640, 480, false);
    begin();
    CHECK(!play_layer.visible());
    CHECK(!touch(SDL_FINGERDOWN, 40, 30));
    frame();
    CHECK(drawn.empty());

    start();
    begin();
    frame();
    CHECK(play_controls_shown());
    for (string_id_t text : { STR_button_a, STR_button_b, STR_button_x, STR_button_y, STR_button_l, STR_button_r,
                              STR_common_start, STR_common_select })
        CHECK(on_screen(tr(text)));
    // not under a screen
    ui_open();
    frame();
    CHECK(!on_screen(tr(STR_common_start)));
    ui_close();
    // "Hide controls" leaves the menu button
    play_toggle_controls();
    CHECK(!play_controls_shown() && play_layer.visible());
    frame();
    CHECK(!on_screen(tr(STR_button_a)));
    CHECK(!touch(SDL_FINGERDOWN, 50, 40));
    CHECK(touch(SDL_FINGERDOWN, 320, 40));
    play_release();
    fake.settings.menu_button_pos = 4;
    play_changed();
    CHECK(!play_layer.visible());
    play_toggle_controls();
    CHECK(play_layer.visible());
    // hidden while a finger is on one: it is let go of
    CHECK(touch(SDL_FINGERDOWN, 50, 40));
    CHECK_EQUAL(play_touch_keys(), bit(DS_L));
    play_toggle_controls();
    CHECK_EQUAL(play_touch_keys(), 0u);

    // from the file
    start();
    ControlLayout layout;
    layout.hidden = { "face" };
    CHECK(layout.save(folder, fake.settings.layout));
    begin();
    frame();
    CHECK(!on_screen(tr(STR_button_a)) && on_screen(tr(STR_button_l)));

    // a pad hides them, unless the setting is off or the player wants them
    start();
    begin();
    const int pad = SDL_JoystickAttachVirtual(SDL_JOYSTICK_TYPE_GAMECONTROLLER, 6, 15, 0);
    CHECK(pad >= 0);
    CHECK(play_layer.visible() && !play_controls_shown());
    frame();
    CHECK(!on_screen(tr(STR_button_a)));
    play_toggle_controls();
    frame();
    CHECK(play_controls_shown() && on_screen(tr(STR_button_a)));
    start();
    fake.settings.hide_controls_with_gamepad = 0;
    begin();
    CHECK(play_controls_shown());
    start();
    begin();
    CHECK(!play_controls_shown());
    SDL_JoystickDetachVirtual(pad);
    CHECK(play_layer.visible() && play_controls_shown());
}

static void test_hud()
{
    start(640, 480, false);
    fake.settings.show_fps = 1;
    begin();
    CHECK(play_layer.visible());
    frame();
    CHECK(drawn.empty()); // no numbers yet
    perf_word = 1600u << 16 | 1599u;
    play_changed();
    frame();
    CHECK(on_screen("100.0%/099.9%"));
    const Drawn *text = find_text("100.0%/099.9%");
    if (text != nullptr) {
        CHECK_EQUAL(std::lround(text->x), std::lround((90 + 7) * 4 / 3.0));
        CHECK_EQUAL(std::lround(text->y), std::lround((16 + 3) * 4 / 3.0));
    }
    perf_word = 0;
    frame();
    CHECK(on_screen("100.0%/099.9%")); // read 4 times a second
    SDL_Delay(260);
    frame();
    CHECK(on_screen("000.0%/000.0%"));

    fake.settings.show_fps = 0;
    fake.settings.show_scale = 1;
    fake.settings.hires_3d = 1;
    fake.settings.internal_resolution = 2; // 4x
    play_changed();
    frame();
    CHECK(on_screen("2x/4x") && !on_screen("000.0%/000.0%"));
    text = find_text("2x/4x");
    CHECK(text != nullptr && std::fabs(text->x + text->w - (640 - 97 * 4 / 3.0f)) < 1.5f);
    page_scale = 0;
    play_changed();
    frame();
    CHECK(on_screen("4x"));
    fake.settings.hires_3d = 0;
    play_changed();
    frame();
    CHECK(on_screen("1x"));
    fake.settings.show_scale = 0;
    CHECK(!play_layer.visible());
}

static void test_turned()
{
    static const struct { int mode, layout, width, height, turn; } cases[] = {
        { 1, 0, 640, 480, 0 }, { 2, 0, 640, 480, 180 }, { 3, 0, 640, 480, 270 }, { 4, 0, 640, 480, 90 },
        { 0, 2, 640, 480, 270 }, { 1, 1, 480, 640, 90 },
    };
    for (const auto &c : cases) {
        start(c.width, c.height);
        fake.settings.rotation_mode = c.mode;
        fake.settings.layout = c.layout;
        begin();
        CHECK_EQUAL(play_turn(), c.turn);
        const float w = static_cast<float>(c.turn % 180 ? c.height : c.width);
        const float h = static_cast<float>(c.turn % 180 ? c.width : c.height);
        // L and A, where the player sees them
        CHECK(touch(SDL_FINGERDOWN, 58, 45, 1));
        CHECK(touch(SDL_FINGERDOWN, w - 58, h - 133, 2));
        CHECK_EQUAL(play_touch_keys(), bit(DS_L) | bit(DS_A));
        frame();
        const Drawn *text = find_text(tr(STR_button_a));
        CHECK(text != nullptr && std::fabs(text->x + text->w / 2 - (w - 58.67f)) < 2);

        // the display of the speed is beside the menu button, or below it
        fake.settings.show_fps = 1;
        perf_word = 1600u << 16 | 1600u;
        play_changed();
        SDL_Delay(260);
        frame();
        text = find_text("100.0%/100.0%");
        CHECK(text != nullptr);
        if (text != nullptr) {
            const bool beside = text->x + text->w < w / 2 - 20;
            CHECK(beside == (w > 500));
            CHECK(beside ? text->y < 30 : text->y > 45);
        }
        perf_word = 0;
    }
}

// --- the presets ---

static void test_presets()
{
    settings_t settings;
    settings_defaults(&settings);
    settings.swap_screens = 1;
    settings_t changed = settings;
    settings_set_preset(changed, 1);
    CHECK_EQUAL(changed.dual_screen_preset, 1);
    CHECK_EQUAL(changed.single_screen, 1);
    CHECK_EQUAL(changed.single_bottom, 0);
    CHECK_EQUAL(changed.layout, 4);
    CHECK_EQUAL(changed.swap_screens, 0);
    CHECK_EQUAL(changed.external_display_type, 2);
    CHECK_EQUAL(changed.external_display_screen, 1);
    settings_set_preset(changed, 2);
    CHECK_EQUAL(changed.single_bottom, 1);
    CHECK_EQUAL(changed.external_display_screen, 0);
    settings_set_preset(changed, 0);
    CHECK_EQUAL(changed.dual_screen_preset, 0);
    CHECK_EQUAL(changed.layout, 4); // the rest stays

    for (const auto &size : { std::pair(640, 480), std::pair(480, 640), std::pair(320, 240), std::pair(1280, 720) }) {
        start(size.first, size.second);
        fake.settings.dual_screen_preset = fake.global.dual_screen_preset = 0;
        begin();
        ui_push(make_presets_screen());
        fake.calls.clear();
        frame();
        CHECK(on_screen(tr(STR_common_dual_screen_presets)) && on_screen(tr(STR_presets_disabled)));
        press(KEY_A);   // "Disabled", which it is
        CHECK_EQUAL(fake.settings.dual_screen_preset, 0);
        CHECK(called("save 0"));
        press(KEY_DOWN);
        press(KEY_A);
        CHECK(called("save 0"));
        CHECK_EQUAL(fake.settings.dual_screen_preset, 1);
        CHECK_EQUAL(fake.settings.layout, 4);
        frame();
        CHECK(on_screen(tr(STR_common_active_3)));
        press(KEY_DOWN);
        press(KEY_A);
        CHECK(called("save 0"));
        CHECK_EQUAL(fake.settings.dual_screen_preset, 2);
        CHECK_EQUAL(fake.settings.single_bottom, 1);
        press(KEY_DOWN);
        press(KEY_A);
        CHECK(called("save 0"));
        CHECK_EQUAL(fake.settings.integer_scale, 1);
        frame();
        CHECK(on_screen(tr(STR_common_integer_scale)));
        press_times(KEY_UP, 5);
        frame();
        press(KEY_A);
        CHECK(called("save 0"));
        CHECK_EQUAL(fake.settings.dual_screen_preset, 0);
        // "Integer scale" only counts for a preset
        press_times(KEY_DOWN, 5);
        press(KEY_A);
        CHECK_EQUAL(fake.settings.integer_scale, 1);
        CHECK_EQUAL(calls_left(), 0u);
        press(KEY_B);
        CHECK(!ui_is_open());
        fake.calls.clear();
    }

    // a game with settings of its own, by touch
    start();
    fake.per_game = true;
    fake.settings.dual_screen_preset = 0;
    begin();
    ui_push(make_presets_screen());
    frame();
    tap_text(tr(STR_presets_bottom_here_top_on_tv));
    CHECK(called("save 1"));
    CHECK_EQUAL(fake.settings.dual_screen_preset, 2);
    CHECK_EQUAL(fake.global.dual_screen_preset, 1); // the default
    ui_close();
}

// --- the editor ---

static void edit()
{
    ui_open();
    ui_push(make_edit_controls_screen());
    frame();
    fake.calls.clear();
}

static bool near(float have, float want, float room = 0.002f) { return std::fabs(have - want) <= room; }

static void test_edit_with_pad()
{
    start(640, 480, false);
    begin();
    edit();
    CHECK(on_screen(tr(STR_common_top_2)) && on_screen(tr(STR_common_bottom_2)));
    CHECK(on_screen(tr(STR_common_save)) && on_screen(tr(STR_common_reset)) && on_screen(tr(STR_common_cancel)));
    CHECK(on_screen("1.00x")); // the top screen is selected
    // the toolbar is not in front of it: half of it at the most
    const Drawn *name = find_text(tr(STR_common_top_2)), *save = find_text(tr(STR_common_save));
    CHECK(name != nullptr && save != nullptr && save->y > name->y + name->h);
    // each press 2 dp, which is 2.67 pixels
    press_times(KEY_RIGHT, 3);
    press(KEY_UP);
    CHECK(near(top.x, 3 * 2.6667f / 640) && near(top.y, -2.6667f / 480));
    CHECK(near(bottom.x, 0));
    // held: the steps get larger
    ui_key(KEY_LEFT, 1);
    run_for(1500);
    ui_key(KEY_LEFT, 0);
    const float far = top.x;
    CHECK(far < -0.1f);
    run_for(200);
    CHECK_EQUAL(top.x, far);
    // X makes it smaller, Y larger, not above 1
    press_times(KEY_X, 3);
    CHECK(near(top.scale, 0.85f));
    CHECK(on_screen("0.85x"));
    ui_key(KEY_X, 1);
    run_for(2500);
    ui_key(KEY_X, 0);
    CHECK(near(top.scale, 0.25f));
    ui_key(KEY_Y, 1);
    run_for(2500);
    ui_key(KEY_Y, 0);
    CHECK(near(top.scale, 1));
    press_times(KEY_X, 2);
    // the next one, round and round
    press(KEY_R1);
    CHECK(on_screen("1.00x"));
    press_times(KEY_X, 4);
    press(KEY_DOWN);
    CHECK(near(bottom.scale, 0.8f) && near(bottom.y, 2.6667f / 480));
    press(KEY_R1);
    CHECK(on_screen("0.90x"));
    press(KEY_L1);
    CHECK(on_screen("0.80x"));
    press(KEY_SELECT); // a screen cannot be hidden
    CHECK_EQUAL(calls_left(), 0u);
    CHECK(file_text().empty());

    // A saves, and the game goes on
    press(KEY_A);
    CHECK(called("layout") && called("closed"));
    CHECK(!ui_is_open());
    ControlLayout saved;
    saved.load(folder, fake.settings.layout);
    CHECK(near(saved.top.x, far) && near(saved.top.scale, 0.9f) && near(saved.bottom.scale, 0.8f));
    CHECK(near(top.x, far) && near(bottom.scale, 0.8f));
    CHECK(file_text().find("name=\"bot_scale\" value=\"0.8\"") != std::string::npos);

    // B puts everything back
    const std::string before = file_text();
    edit();
    press_times(KEY_DOWN, 5);
    CHECK(!near(top.y, saved.top.y));
    press(KEY_B);
    CHECK(called("layout") && !ui_is_open());
    CHECK(near(top.y, saved.top.y));
    CHECK(file_text() == before);
    // also when something else closes it
    edit();
    press(KEY_DOWN);
    ui_close();
    CHECK(near(top.y, saved.top.y));

    // Start asks, and then empties the file at once
    edit();
    press(KEY_START);
    frame();
    CHECK(on_screen(tr(STR_menu_edit_controls)));
    press(KEY_A); // Cancel
    CHECK(ui_is_open() && file_text() == before);
    press(KEY_START);
    press(KEY_RIGHT);
    press(KEY_A);
    frame();
    CHECK(ui_is_open());
    CHECK(called("layout"));
    CHECK(near(top.scale, 1) && near(top.x, 0) && near(bottom.scale, 1));
    CHECK(file_text().find("top_scale") == std::string::npos && !file_text().empty());
    press(KEY_B);
    CHECK(!ui_is_open());
}

static void test_edit_thimsy()
{
    // A layout that Nano wrote: a screen at 1.5x, and what this program does not know.
    start(640, 480, false);
    {
        std::ofstream file(layout_file(), std::ios::binary);
        file << "<?xml version='1.0' encoding='utf-8' standalone='yes' ?>\n<map>\n"
                "    <float name=\"top_scale\" value=\"1.5\" />\n    <float name=\"top_offx\" value=\"0.375\" />\n"
                "    <float name=\"top_offy\" value=\"-0.125\" />\n    <float name=\"bot_scale\" value=\"0.5\" />\n"
                "    <string name=\"background_uri\">content://a/b</string>\n    <float name=\"dpad_x\" value=\"12.5\" />\n"
                "    <int name=\"new_thing\" value=\"7\" />\n</map>\n";
    }
    begin();
    app_layout_changed();
    edit();
    CHECK(on_screen("1.50x"));
    press(KEY_X);
    CHECK(near(top.scale, 1.45f)); // not at once 1
    press(KEY_LEFT);
    press(KEY_A);
    ControlLayout saved;
    saved.load(folder, fake.settings.layout);
    CHECK(near(saved.top.scale, 1.45f) && near(saved.top.x, 0.375f - 2.6667f / 640) && near(saved.top.y, -0.125f));
    CHECK(near(saved.bottom.scale, 0.5f) && near(saved.controls[DPAD].x, 12.5f));
    CHECK(saved.background == "content://a/b");
    CHECK(file_text().find("name=\"new_thing\" value=\"7\"") != std::string::npos);

    // swapped, the touch screen is in the large place, and that is what is moved
    fake.settings.swap_screens = 1;
    const screens_t *screens = app_screens();
    CHECK(near(screens->bottom.w, 320 * 1.45f, 0.1f) && near(screens->top.w, 160, 0.1f));
    edit();
    press(KEY_R1);
    CHECK(on_screen("1.45x"));
    press(KEY_X);
    press(KEY_A);
    saved.load(folder, 0);
    CHECK(near(saved.top.scale, 1.4f) && near(saved.bottom.scale, 0.5f));
    fake.settings.swap_screens = 0;

    // another layout has its own places, and leaves these alone
    fake.settings.layout = LAYOUT_LARGE;
    app_layout_changed();
    CHECK(near(top.scale, 1) && near(bottom.scale, 1));
    edit();
    press(KEY_X);
    press(KEY_A);
    CHECK(near(top.scale, 0.95f) && file_text().find("name=\"large_top_scale\" value=\"0.95\"") != std::string::npos);
    fake.settings.layout = LAYOUT_SIDE_BY_SIDE;
    app_layout_changed();
    CHECK(near(top.scale, 1.4f) && near(bottom.scale, 0.5f));

    // one screen alone: only that can be chosen
    start(640, 480, false);
    fake.settings.dual_screen_preset = 0;
    fake.settings.single_screen = fake.settings.single_bottom = 1;
    begin();
    edit();
    press(KEY_R1);
    CHECK(!on_screen(tr(STR_common_top_2)) && on_screen(tr(STR_common_bottom_2)));
    press(KEY_RIGHT);
    CHECK(near(top.x, 0) && bottom.x > 0.003f);
    press(KEY_B);
}

static void drag(float x, float y, float to_x, float to_y)
{
    finger(SDL_FINGERDOWN, x, y);
    frame();
    for (int i = 1; i <= 4; i++) {
        const float part = static_cast<float>(i) / 4;
        finger(SDL_FINGERMOTION, x + (to_x - x) * part, y + (to_y - y) * part);
        frame();
    }
    finger(SDL_FINGERUP, to_x, to_y);
    frame();
    frame();
}

static void test_edit_with_touch()
{
    for (int mode : { 0, 2, 3 }) {
        start(640, 480);
        fake.settings.rotation_mode = mode;
        fake.settings.extra_function_1 = SPECIAL_MICROPHONE_NOISE;
        begin();
        edit();
        const float w = mode == 3 ? 480 : 640, h = mode == 3 ? 640 : 480;
        CHECK(!on_screen("1.00x")); // nothing is selected yet
        CHECK(on_screen(tr(STR_button_a)) && on_screen(tr(STR_menu_mic)));
        // the D-pad follows the finger, also after it got larger
        drag(100, h - 100, 130, h - 160);
        CHECK(on_screen("DPAD") && on_screen("1.00x"));
        press_times(KEY_Y, 4);
        CHECK(on_screen("1.20x"));
        drag(130, h - 160, 170, h - 160);
        // Select hides it, and it stays there to be shown again
        press(KEY_SELECT);
        // a tap on something else, and beside everything
        tap(w - 110, h - 300);
        CHECK(!on_screen("DPAD") && on_screen("1.00x"));
        if (mode == 0) {
            tap(360, 385);
            CHECK(!on_screen("1.00x"));
        }
        // the menu button, with keys
        tap(w / 2, 40);
        CHECK(on_screen("MENU"));
        press_times(KEY_DOWN, 3);
        // the top screen
        if (mode == 0)
            drag(20, 200, 40, 170);
        CHECK_EQUAL(calls_left(), 0u);
        tap_text(tr(STR_common_save));
        CHECK(called("layout") && !ui_is_open());
        ControlLayout saved;
        saved.load(folder, fake.settings.layout);
        CHECK(near(saved.controls[DPAD].x, 70 * 0.75f, 0.1f) && near(saved.controls[DPAD].y, -60 * 0.75f, 0.1f));
        CHECK(near(saved.controls[DPAD].scale, 1.2f));
        CHECK_EQUAL(saved.hidden.count("dpad"), 1u);
        CHECK(near(saved.controls[MENU_BUTTON].y, 6, 0.1f) && near(saved.controls[MENU_BUTTON].x, 0));
        CHECK(near(saved.controls[FACE].x, 0) && near(saved.bottom.x, 0));
        if (mode == 0)
            CHECK(near(saved.top.x, 20 / 640.0f, 0.001f) && near(saved.top.y, -30 / 480.0f, 0.001f));
        // and the game's controls use it at once
        frame();
        CHECK(!touch(SDL_FINGERDOWN, 170, h - 160) && on_screen(tr(STR_button_a)));
    }
}

static void test_edit_toolbar()
{
    start(640, 480);
    begin();
    edit();
    const Drawn before = find_text(tr(STR_common_save)) ? *find_text(tr(STR_common_save)) : Drawn();
    // by its handle: down, and then far out of the display, where it stops
    const float handle = before.x - 60;
    drag(handle, before.y + 8, handle, before.y + 108);
    const Drawn *moved = find_text(tr(STR_common_save));
    CHECK(moved != nullptr && near(moved->y - before.y, 100, 1) && near(moved->x, before.x, 1));
    if (moved != nullptr)
        drag(handle, moved->y + 8, handle - 600, moved->y - 600);
    moved = find_text(tr(STR_common_save));
    CHECK(moved != nullptr && moved->y >= 0 && moved->x > 0);
    // back by the same way it is under the finger again
    if (moved != nullptr) {
        const Drawn at = *moved;
        drag(at.x - 60, at.y + 8, at.x - 10, at.y + 58);
        moved = find_text(tr(STR_common_save));
        CHECK(moved != nullptr && near(moved->x - at.x, 50, 1) && near(moved->y - at.y, 50, 1));
    }
    // the slider, by a drag from its left end to its right one and by a tap
    tap(240, 450);
    CHECK(on_screen("STARTSELECT"));
    const Drawn *less = find_text(tr(STR_button_l)), *value = find_text("1.00x");
    if (less != nullptr && value != nullptr) {
        const float y = value->y + value->h / 2 + 45, left = less->x + 40, right = value->x - 110;
        finger(SDL_FINGERDOWN, left, y);
        frame();
        frame(); // the first one with a new finger does not show it
        CHECK(!on_screen("1.00x"));
        finger(SDL_FINGERMOTION, left - 100, y);
        frame();
        CHECK(on_screen("0.50x"));
        finger(SDL_FINGERMOTION, right + 300, y - 100); // it need not stay on it
        frame();
        CHECK(on_screen("2.00x"));
        finger(SDL_FINGERUP, right + 300, y - 100);
        frame();
        CHECK(on_screen("STARTSELECT") && on_screen("2.00x"));
        tap(left + 20, y);
        CHECK(on_screen("STARTSELECT") && !on_screen("2.00x"));
    }
    // Cancel
    fake.calls.clear();
    tap_text(tr(STR_common_cancel));
    CHECK(!ui_is_open() && file_text().empty());
}

static void test_edit_all()
{
    // R goes through all that is there, in both ways, and each text fits
    for (const auto &size : { std::pair(640, 480), std::pair(480, 320), std::pair(480, 640), std::pair(1280, 720) }) {
        start(size.first, size.second);
        fake.settings.extra_function_1 = 1;
        fake.settings.extra_function_2 = 99;
        fake.settings.extra_function_3 = 4;
        begin();
        edit();
        const char *const labels[] = { "DPAD", "FACE", "LBTN", "RBTN", "STARTSELECT", "MENU", "EXTRA" };
        press_times(KEY_R1, 2);
        CHECK(on_screen("1.00x"));
        for (const char *label : labels) {
            press(KEY_R1);
            CHECK(on_screen(label));
            press(KEY_Y);
            CHECK(on_screen("1.05x"));
        }
        press(KEY_R1);
        CHECK(!on_screen("EXTRA"));
        press(KEY_L1);
        CHECK(on_screen("EXTRA"));
        press(KEY_B);
    }
}

// --- the touch pointer ---

// Something of this colour was drawn at the place, up to the soft edge of a sharp
// corner.
static bool drawn_at(float x, float y, ImU32 color)
{
    for (const ImDrawList *list : ImGui::GetDrawData()->CmdLists)
        for (const ImDrawVert &vertex : list->VtxBuffer)
            if (vertex.col == color && std::fabs(vertex.pos.x - x) < 4 && std::fabs(vertex.pos.y - y) < 4)
                return true;
    return false;
}

// The pointer, in a picture that may be turned.
static bool pointer_at(float x, float y, ImU32 color)
{
    layout_to_window(app_screens(), &x, &y);
    return drawn_at(x, y, color);
}

static void test_pointer()
{
    const std::string hint = tr(STR_linux_pointer_hint);
    auto hint_text = [&] { return !drawn.empty() ? drawn.front().text : std::string(); };
    for (int layout : { 0, 1, 2, 4 }) {
        start(640, 480, false);
        mouse_seen = pen_pressed = false;
        fake.settings.layout = layout;
        fake.settings.dual_screen_preset = 0;
        begin();
        frame();
        CHECK(ImGui::GetCurrentContext() == nullptr); // nothing without it
        fake.pen = true;
        const rect_t &screen = app_screens()->bottom;
        pen_x = screen.x + screen.w / 2;
        pen_y = screen.y + screen.h / 2;
        frame();
        CHECK(pointer_at(pen_x, pen_y, color::WHITE));  // the tip is the place
        CHECK(!hint_text().empty() && hint.rfind(hint_text().substr(0, 6), 0) == 0);
        const Drawn &line = drawn.front();
        if (layout != 4) // which has no free place
            CHECK(line.y + line.h <= screen.y || line.y >= screen.y + screen.h || line.x >= screen.x + screen.w
                  || line.x + line.w <= screen.x);
        else
            CHECK(std::fabs(line.y - pen_y) > 60);
        pen_pressed = true;
        frame();
        CHECK(pointer_at(pen_x, pen_y, color::GREEN) && !pointer_at(pen_x, pen_y, color::WHITE));
        pen_pressed = false;
    }
    // the hint goes, and comes again with the pointer
    SDL_Delay(5100);
    frame();
    CHECK(drawn.empty() && drawn_at(pen_x, pen_y, color::WHITE));
    fake.pen = false;
    frame();
    fake.pen = true;
    frame();
    CHECK(!drawn.empty());
    // a mouse needs none, and is over an open screen too
    fake.pen = false;
    mouse_seen = true;
    frame();
    CHECK(drawn.empty() && drawn_at(pen_x, pen_y, color::WHITE));
    ui_open();
    pen_x = 33;
    pen_y = 44;
    frame();
    CHECK(drawn_at(33, 44, color::WHITE));
    ui_close();
    mouse_seen = false;
    // turned with the picture, at every corner
    start(640, 480, false);
    fake.settings.layout = 2;
    fake.settings.rotation_mode = 1;
    begin();
    if (play_turn() == 90 || play_turn() == 270) {
        fake.pen = true;
        pen_x = 100;
        pen_y = 200;
        frame();
        CHECK(play_turn() == 90 ? drawn_at(640 - 200, 100, color::WHITE) : drawn_at(200, 480 - 100, color::WHITE));
        fake.pen = false;
    }
}

int main(int argc, char **argv)
{
    if (argc != 2)
        return 2;
    folder = argv[1];
    if (std::system(("mkdir -p '" + folder + "'").c_str()) != 0)
        return 2;
    SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMECONTROLLER) != 0) {
        std::cerr << SDL_GetError() << "\n";
        return 1;
    }
    for (auto test : { test_places, test_hits, test_directions, test_fingers, test_functions, test_shown, test_hud,
                       test_turned, test_presets, test_edit_with_pad, test_edit_thimsy, test_edit_with_touch,
                       test_edit_toolbar, test_edit_all, test_pointer })
        test();
    play_stop();
    test_stop();
    SDL_Quit();
    return check_result("play");
}
