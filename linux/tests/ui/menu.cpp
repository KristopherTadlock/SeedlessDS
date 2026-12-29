// The game menu, the dialogs, the rows and what is around them, with keys and
// touches. It runs once in each language.
#include <algorithm>
#include <cmath>
#include <fstream>

#include "harness.h"

struct Size {
    int width, height, turn;
};
// handhelds of 480p to 1080p, a small and an upright one, and turned ones
static const Size sizes[] = {
    { 640, 480, 0 }, { 480, 320, 0 }, { 1280, 720, 0 }, { 1024, 768, 0 }, { 1920, 1152, 0 }, { 1080, 1240, 0 },
    { 480, 854, 0 }, { 720, 720, 0 }, { 640, 480, 90 }, { 640, 480, 180 }, { 1280, 720, 270 },
};

static void start(const Size &size)
{
    test_start(size.width, size.height);
    fake.turn = size.turn;
}

static void open_menu()
{
    ui_open();
    frame();
    press_times(KEY_UP, 20);
    press_times(KEY_LEFT, 20);
    CHECK(called("opened"));
    called("icon");
}

static bool layout_row;    // "Change layout" is to be there: not with the defaults

// All rows, in the app's order.
static std::vector<std::string> rows()
{
    std::vector<std::string> all = { tr(STR_menu_resume), tr(STR_linux_touch_pointer), tr(STR_common_settings),
                                     tr(STR_common_game_settings),
                                     tr(STR_common_save_state), tr(STR_common_load_state), tr(STR_common_cheats) };
    if (fake.title != nullptr)
        all.push_back(tr(STR_common_achievements));
    if (fake.title != nullptr && fake.leaderboards)
        all.push_back(tr(STR_common_leaderboards));
    all.push_back(tr(STR_menu_edit_controls));
    if (fake.touch)
        all.push_back(tr(fake.controls ? STR_menu_hide_controls : STR_menu_show_controls));
    all.push_back(tr(STR_common_swap_screens));
    all.push_back(tr(STR_common_dual_screen_presets));
    if (layout_row)
        all.push_back(tr(STR_menu_change_layout));
    all.push_back(tr(fake.lid ? STR_menu_open_lid : STR_menu_close_lid));
    all.push_back(tr(STR_common_help));
    all.push_back(tr(STR_common_reset));
    all.push_back(tr(STR_menu_exit));
    return all;
}

static void select_row(string_id_t text)
{
    const std::vector<std::string> all = rows();
    const auto found = std::find(all.begin(), all.end(), tr(text));
    CHECK(found != all.end());
    press_times(KEY_RIGHT, static_cast<int>(found - all.begin()));
}

static void test_rows()
{
    for (const Size &size : sizes) {
        for (int variant = 0; variant < 3; variant++) {
            start(size);
            layout_row = variant == 1;
            if (variant == 1) {
                fake.settings.dual_screen_preset = 0;
                fake.touch = true;
                fake.title = "A Rather Long Name of a Game: The Second Part of It";
                fake.leaderboards = true;
                fake.earned = 103;
                fake.total = 240;
                fake.per_game = true;
            } else if (variant == 2) {
                fake.icon = false;
                fake.lid = true;
                fake.settings.dual_screen_preset = 0;
                fake.settings.single_screen = 1;
            }
            open_menu();
            const std::vector<std::string> want = rows();
            CHECK_EQUAL(want.size(), variant == 1 ? 18 : 14);
            CHECK(on_screen(tr(STR_menu_paused)));
            CHECK(on_screen(tr(fake.per_game ? STR_menu_per_game_settings : STR_menu_global_settings)));
            CHECK(on_screen(tr(fake.per_game ? STR_common_active_3 : STR_menu_global_2)));
            CHECK_EQUAL(on_screen(" 103/240"), variant == 1);
            for (size_t i = 0; i < want.size(); i++) {
                // the selected row is there, with its whole name
                const Drawn *text = find_text(want[i]);
                if (text == nullptr || text->cut) {
                    check_failures++;
                    std::cerr << "FAILED: \"" << want[i] << "\" is not on " << size.width << "x" << size.height << "/"
                              << size.turn << ": " << screen_texts() << "\n";
                }
                press(KEY_RIGHT);
            }
            // nothing is written over something else
            for (size_t i = 0; i < drawn.size(); i++)
                for (size_t j = 0; j < i; j++) {
                    const Drawn &a = drawn[i], &b = drawn[j];
                    if (a.x + 1 < b.x + b.w && b.x + 1 < a.x + a.w && a.y + a.h * 0.3f < b.y + b.h
                        && b.y + b.h * 0.3f < a.y + a.h) {
                        check_failures++;
                        std::cerr << "FAILED: \"" << a.text << "\" is over \"" << b.text << "\" on " << size.width << "x"
                                  << size.height << "\n";
                    }
                }
            press(KEY_B);
            CHECK(!ui_is_open());
            CHECK(called("closed"));
            CHECK_EQUAL(calls_left(), 0);
        }
    }
}

// EmulatorScreen.kt: `!(configuredSingle && extDisplayType != 0)`
static void test_layout_row()
{
    for (int preset : { 0, 1, 2 })
        for (int single : { 0, 1 })
            for (int external : { 0, 1, 2 }) {
                test_start();
                fake.settings.dual_screen_preset = preset;
                fake.settings.single_screen = single;
                fake.settings.external_display_type = external;
                open_menu();
                const bool wanted = external == 0 || (preset == 0 && single == 0);
                press_times(KEY_RIGHT, 10); // the row behind the presets
                CHECK_EQUAL(on_screen(tr(STR_menu_change_layout)), wanted);
                press(KEY_A);
                CHECK_EQUAL(called("shortcut 8 0"), wanted);
                CHECK_EQUAL(called("lid 1"), !wanted);
            }
}

static void test_actions()
{
    static const struct {
        string_id_t row;
        const char *call;
        bool closes;
    } actions[] = {
        { STR_menu_resume, "", true }, { STR_linux_touch_pointer, "pen 1", true }, { STR_common_settings, "settings", false },
        { STR_common_game_settings, "game settings", false }, { STR_common_save_state, "states", false },
        { STR_common_load_state, "load", false }, { STR_common_cheats, "cheats", false },
        { STR_common_achievements, "achievements", false }, { STR_common_leaderboards, "leaderboards", false },
        { STR_menu_edit_controls, "edit controls", false }, { STR_menu_hide_controls, "controls", true },
        { STR_common_swap_screens, "shortcut 4 0", true }, { STR_common_dual_screen_presets, "presets", false },
        { STR_menu_change_layout, "shortcut 8 0", true }, { STR_menu_close_lid, "lid 1", true },
        { STR_common_help, "help", false },
    };
    for (bool by_touch : { false, true }) {
        for (const auto &action : actions) {
            test_start();
            fake.settings.dual_screen_preset = 0;
            layout_row = true;
            fake.touch = true;
            fake.title = "Smoke";
            fake.leaderboards = true;
            open_menu();
            select_row(action.row);
            if (by_touch)
                tap_text(tr(action.row));
            else
                press(KEY_A);
            if (*action.call != 0)
                CHECK(called(action.call));
            CHECK_EQUAL(called("closed"), action.closes);
            CHECK_EQUAL(ui_is_open() != 0, !action.closes);
            if (!action.closes) {
                // the other screen, and back to the menu at the same row
                CHECK(on_screen(tr(action.row)));
                CHECK(!on_screen(tr(STR_menu_paused)));
                if (by_touch)
                    tap(20, 20);
                else
                    press(KEY_B);
                frame();
                CHECK(on_screen(tr(STR_menu_paused)));
                press(KEY_A);
                CHECK(called(action.call));
            }
            CHECK_EQUAL(calls_left(), 0);
        }
    }
    layout_row = false;
    test_start();
    fake.lid = true;
    open_menu();
    select_row(STR_menu_open_lid);
    press(KEY_ENTER);
    CHECK(called("lid 0"));

    // the touch pointer is one step away, and goes the same way
    test_start();
    open_menu();
    CHECK(on_screen(tr(STR_linux_off)));
    press(KEY_RIGHT);
    press(KEY_A);
    CHECK(called("pen 1") && !ui_is_open());
    test_start();
    fake.pen = true;
    open_menu();
    CHECK(on_screen(tr(STR_linux_on)));
    select_row(STR_linux_touch_pointer);
    press(KEY_A);
    CHECK(called("pen 0") && !ui_is_open());

    // what opened the menu closes it, from the first row on
    for (int code : { KEY_GUIDE, KEY_BACK, KEY_ESCAPE, KEY_B }) {
        test_start();
        open_menu();
        press(code);
        CHECK(!ui_is_open());
    }
    // a place without a row resumes, a key that nothing uses does not
    test_start();
    open_menu();
    press(KEY_X);
    press(KEY_L1);
    CHECK(ui_is_open());
    tap(3, 200);
    CHECK(!ui_is_open());

    // the row is still selected the next time
    test_start();
    open_menu();
    select_row(STR_common_help);
    press(KEY_B);
    fake.calls.clear();
    ui_open();
    frame();
    press(KEY_A);
    CHECK(called("help"));
}

static void test_icon()
{
    // the letter is there instead of an icon
    test_start();
    open_menu();
    CHECK(!on_screen("S"));
    test_start();
    fake.icon = false;
    open_menu();
    CHECK(on_screen("S"));
    // a game without one, an archive, and a file that is gone: nobody asks
    test_start();
    std::ofstream(fake.rom, std::ios::binary) << std::string(1000, '\0');
    fake.game = "\xe3\x83\x9d\xe3\x82\xb1";
    ui_open();
    frame();
    CHECK(!called("icon") && on_screen("\xe3\x83\x9d"));
    for (const char *name : { "game.zip", "gone.nds" }) {
        test_start();
        fake.rom = name;
        ui_open();
        frame();
        CHECK(!called("icon"));
    }
}

static void test_confirm()
{
    static const struct {
        string_id_t row, title, text;
        const char *call;
    } questions[] = {
        { STR_common_reset, STR_menu_reset_the_game, STR_menu_unsaved_progress_will_be_lost, "reset" },
        { STR_menu_exit, STR_menu_exit_the_game, STR_menu_the_emulator_will_close_and_unsaved_progress, "exit" },
    };
    for (const auto &question : questions) {
        for (int way = 0; way < 7; way++) {
            test_start();
            open_menu();
            select_row(question.row);
            press(KEY_A);
            frame();
            CHECK(on_screen(tr(question.title)));
            CHECK(on_screen(tr(STR_common_cancel)));
            bool yes = false;
            switch (way) {
            case 0: press(KEY_A); break;    // "Cancel" is selected first
            case 1: press(KEY_B); break;
            case 2: press(KEY_RIGHT); press(KEY_A); yes = true; break;
            case 3: press(KEY_RIGHT); press(KEY_LEFT); press(KEY_A); break;
            case 4: tap_text(tr(STR_common_cancel)); break;
            case 5: tap(4, 4); break;       // beside it
            case 6: tap_text(tr(question.row)); yes = true; break;
            }
            CHECK_EQUAL(called(question.call), yes);
            CHECK(!on_screen(tr(question.title)));
            const bool closed = yes && question.row == STR_common_reset;
            CHECK_EQUAL(ui_is_open() != 0, !closed); // the exit ends the program
            CHECK_EQUAL(called("closed"), closed);
            CHECK_EQUAL(calls_left(), 0);
        }
    }
}

static void test_held_keys()
{
    test_start();
    open_menu();
    press(KEY_RIGHT);
    ui_key(KEY_RIGHT, 1);
    run_for(200);
    ui_key(KEY_RIGHT, 0);
    frame();
    press(KEY_A);
    CHECK(called("settings")); // one step
    press(KEY_B);
    press_times(KEY_LEFT, 2);

    ui_key(KEY_RIGHT, 1);
    run_for(2500); // more than all rows
    ui_key(KEY_RIGHT, 0);
    frame();
    press(KEY_A);
    CHECK(on_screen(tr(STR_menu_exit_the_game)));
    press(KEY_B);
    press_times(KEY_LEFT, 20);

    // Accept does not repeat
    press_times(KEY_RIGHT, 2);
    ui_key(KEY_A, 1);
    run_for(600);
    ui_key(KEY_A, 0);
    CHECK(called("settings"));
    CHECK_EQUAL(calls_left(), 0);
    press(KEY_B);

    // the stick, one step each time
    ui_stick(1, 0);
    frame();
    ui_stick(0, 0);
    ui_stick(0.9f, 0.6f);
    frame();
    ui_stick(0, 0);
    press(KEY_A);
    CHECK(called("states"));

    // nothing is drawn while nothing happens
    frame();
    CHECK_EQUAL(ui_next_ms(), -1);
}

static void test_touch()
{
    test_start(480, 320);
    open_menu();
    const float before = find_text(tr(STR_menu_resume))->y;
    finger(SDL_FINGERDOWN, 200, 250);
    frame();
    finger(SDL_FINGERDOWN, 60, 100, 2); // a second finger is none of its business
    finger(SDL_FINGERUP, 60, 100, 2);
    for (int y = 240; y >= 150; y -= 10) {
        finger(SDL_FINGERMOTION, 200, static_cast<float>(y));
        frame();
    }
    finger(SDL_FINGERUP, 200, 150);
    frame();
    frame();
    CHECK(ui_is_open()); // a drag is no tap
    const Drawn *moved = find_text(tr(STR_common_settings));
    CHECK(moved == nullptr || moved->y < before - 50);
    CHECK_EQUAL(calls_left(), 0);

    // a finger that slips off a row
    start({ 640, 480, 0 });
    open_menu();
    const Drawn help = *find_text(tr(STR_common_settings));
    finger(SDL_FINGERDOWN, help.x, help.y);
    finger(SDL_FINGERMOTION, help.x + 60, help.y);
    finger(SDL_FINGERUP, help.x + 60, help.y);
    frame();
    CHECK_EQUAL(calls_left(), 0);

    // A tap waits for a picture, and one that Thimsy's Quick Menu got meanwhile
    // is forgotten: also one whose start was seen before.
    const Drawn row = *find_text(tr(STR_common_settings));
    const float x = row.x + 4, y = row.y + 4;
    finger(SDL_FINGERDOWN, x, y);
    finger(SDL_FINGERUP, x, y);
    frame();
    CHECK_EQUAL(calls_left(), 0);
    CHECK_EQUAL(ui_next_ms(), 0);
    ui_forget_touch();
    frame();
    frame();
    CHECK_EQUAL(calls_left(), 0);
    finger(SDL_FINGERDOWN, x, y);
    frame();
    ui_forget_touch();
    finger(SDL_FINGERUP, x, y);
    frame();
    frame();
    CHECK_EQUAL(calls_left(), 0);
    CHECK(ui_is_open());
    finger(SDL_FINGERDOWN, x, y);
    finger(SDL_FINGERUP, x, y);
    frame();
    frame();
    CHECK(called("settings"));

    // turned with the picture
    for (int turn : { 90, 180, 270 }) {
        start({ 640, 480, turn });
        open_menu();
        tap_text(tr(STR_common_settings));
        CHECK(called("settings"));
        const ImDrawData *data = ImGui::GetDrawData();
        CHECK(data->DisplaySize.x == 640 && data->DisplaySize.y == 480);
        float low_x = 1e9f, low_y = 1e9f, high_x = -1e9f, high_y = -1e9f;
        for (const ImDrawList *list : data->CmdLists) {
            for (const ImDrawVert &vertex : list->VtxBuffer) {
                low_x = std::min(low_x, vertex.pos.x);
                low_y = std::min(low_y, vertex.pos.y);
                high_x = std::max(high_x, vertex.pos.x);
                high_y = std::max(high_y, vertex.pos.y);
            }
            for (const ImDrawCmd &command : list->CmdBuffer)
                CHECK(command.ClipRect.x >= 0 && command.ClipRect.y >= 0 && command.ClipRect.z <= 640
                      && command.ClipRect.w <= 480 && command.ClipRect.z > command.ClipRect.x
                      && command.ClipRect.w > command.ClipRect.y);
        }
        CHECK(low_x == 0 && low_y == 0 && high_x == 640 && high_y == 480);
    }
}

// How far the mouse moves on the picture as it is seen, or its button.
static void mouse(Uint32 type, int x, int y = 0, Uint32 which = 0)
{
    SDL_Event event = {};
    event.type = type;
    if (type == SDL_MOUSEMOTION) {
        event.motion.which = which;
        event.motion.xrel = x;
        event.motion.yrel = y;
    } else {
        event.button.which = which;
        event.button.button = static_cast<Uint8>(x);
        event.button.state = type == SDL_MOUSEBUTTONDOWN ? SDL_PRESSED : SDL_RELEASED;
    }
    ui_event(&event);
}

static void mouse_to(float to_x, float to_y)
{
    float x, y;
    int pressed;
    mouse(SDL_MOUSEMOTION, 1); // the first move puts it in the middle
    ui_mouse_place(&x, &y, &pressed);
    mouse(SDL_MOUSEMOTION, static_cast<int>(std::lround(to_x - x)), static_cast<int>(std::lround(to_y - y)));
    ui_mouse_place(&x, &y, &pressed);
    CHECK(std::fabs(x - to_x) <= 1 && std::fabs(y - to_y) <= 1);
}

// Thimsy's Mouse Mode over the menus.
static void test_mouse()
{
    float x, y;
    int pressed;
    for (const Size &size : sizes) {
        start(size);
        const float w = static_cast<float>(size.turn % 180 ? size.height : size.width);
        const float h = static_cast<float>(size.turn % 180 ? size.width : size.height);
        open_menu();
        CHECK(!ui_mouse_place(&x, &y, &pressed));
        mouse(SDL_MOUSEMOTION, 40, 0, SDL_TOUCH_MOUSEID);   // what SDL makes of a finger
        CHECK(!ui_mouse_place(&x, &y, &pressed));
        mouse(SDL_MOUSEMOTION, 0, 0);   // where it rests
        CHECK(!ui_mouse_place(&x, &y, &pressed));

        // from the middle, and no further than the edges
        mouse(SDL_MOUSEMOTION, 10, -5);
        CHECK(ui_mouse_place(&x, &y, &pressed) && !pressed);
        CHECK(std::fabs(x - (w / 2 + 10)) <= 1 && std::fabs(y - (h / 2 - 5)) <= 1);
        mouse(SDL_MOUSEMOTION, 9000, 9000);
        ui_mouse_place(&x, &y, &pressed);
        CHECK(x == w - 1 && y == h - 1);
        mouse(SDL_MOUSEMOTION, -9000, -9000);
        ui_mouse_place(&x, &y, &pressed);
        CHECK(x == 0 && y == 0);

        // a click where it is; the right button is nothing
        const Drawn *found = find_text(tr(STR_common_settings));
        CHECK(found != nullptr);
        if (found == nullptr)
            continue;
        mouse_to(found->x + found->w / 2, found->y + found->h / 2);
        for (int button : { SDL_BUTTON_RIGHT, SDL_BUTTON_LEFT }) {
            CHECK(!called("settings"));
            mouse(SDL_MOUSEBUTTONDOWN, button);
            frame();
            CHECK_EQUAL(ui_mouse_place(&x, &y, &pressed) && pressed, button == SDL_BUTTON_LEFT);
            mouse(SDL_MOUSEBUTTONUP, button);
            frame();
            frame();
        }
        CHECK(called("settings"));
        CHECK(ui_mouse_place(&x, &y, &pressed) && !pressed);
    }

    // a press that moves away is a drag and chooses nothing
    test_start();
    open_menu();
    const Drawn *found = find_text(tr(STR_common_settings));
    CHECK(found != nullptr);
    if (found == nullptr)
        return;
    mouse_to(found->x + found->w / 2, found->y + found->h / 2);
    mouse(SDL_MOUSEBUTTONDOWN, SDL_BUTTON_LEFT);
    frame();
    mouse(SDL_MOUSEMOTION, 60, 0);
    frame();
    mouse(SDL_MOUSEBUTTONUP, SDL_BUTTON_LEFT);
    frame();
    frame();
    CHECK(!called("settings"));

    // it stays as long as it is pressed, and goes when it has rested
    mouse(SDL_MOUSEBUTTONDOWN, SDL_BUTTON_LEFT);
    run_for(4300);
    CHECK(ui_mouse_place(&x, &y, &pressed) && pressed);
    mouse(SDL_MOUSEBUTTONUP, SDL_BUTTON_LEFT);
    frame();
    run_for(3000);
    CHECK(ui_mouse_place(&x, &y, &pressed));
    run_for(1300);
    CHECK(!ui_mouse_place(&x, &y, &pressed));

    // the next menu begins without it, also when a button is still down
    mouse(SDL_MOUSEBUTTONDOWN, SDL_BUTTON_LEFT);
    ui_close_all();
    open_menu();
    CHECK(!ui_mouse_place(&x, &y, &pressed) && !pressed);
    ui_close_all();
    mouse(SDL_MOUSEMOTION, 5, 5); // the game's
    CHECK(!ui_mouse_place(&x, &y, &pressed));
}

static void test_context()
{
    test_start();
    fake.playing = false;
    ui_open(); // while the game loads
    frame();
    CHECK(!ui_is_open());
    CHECK(ImGui::GetCurrentContext() == nullptr);
    fake.playing = true;
    frame();
    CHECK(ui_is_open());
    CHECK(called("opened"));
    ui_open();
    CHECK(called("icon"));
    CHECK_EQUAL(calls_left(), 0); // not twice
    CHECK(ImGui::GetCurrentContext() != nullptr);
    ui_close();
    CHECK(called("closed"));
    frame();
    CHECK(ImGui::GetCurrentContext() == nullptr); // at once
    ui_key(KEY_A, 1);                             // too late for it
    ui_stick(1, 1);
    CHECK_EQUAL(ui_event(nullptr), 0);

    // the layers, without and with a screen
    fake.controls_layer = fake.pop_up = true;
    frame();
    CHECK(on_screen("touch controls") && on_screen("pop-up"));
    open_menu();
    CHECK(!on_screen("touch controls") && on_screen("pop-up") && !on_screen("pointer"));
    fake.pen_layer = true; // a mouse, over everything
    frame();
    CHECK(on_screen("pointer") && drawn.back().text == "pointer");
    fake.pen_layer = false;
    frame();
    ui_next_ms();
    fake.pop_up = false;
    CHECK_EQUAL(ui_next_ms(), 0); // it has to go from the display
    ui_close();
    fake.pop_up = true;
    fake.controls_layer = false;
    frame();
    fake.pop_up = false;
    fake.pen_layer = true; // alone over the game
    frame();
    CHECK(on_screen("pointer") && !on_screen("pop-up"));
    fake.pen_layer = false;
    fake.pop_up = false;
    frame();
    CHECK(ImGui::GetCurrentContext() != nullptr); // a little later, for the next pop-up
    for (int i = 0; i < 130; i++)
        frame();
    CHECK(ImGui::GetCurrentContext() == nullptr);

    // an incomplete package still has a menu
    ui_hooks.fonts = "/nowhere";
    ui_hooks.cjk_font = "/nowhere";
    fake.calls.clear();
    open_menu();
    CHECK(on_screen(tr(STR_menu_resume)));
    // fonts that are none
    ui_close();
    frame();
    ui_hooks.cjk_font = "/proc/self/exe";
    fake.calls.clear();
    open_menu();
    CHECK(on_screen(tr(STR_menu_resume)));
}

static std::string entered;
static int entries;

static void enter(const std::string &text, int max, bool masked)
{
    entered = "(none)";
    ui_enter_text("Title", text, max, masked, [](const std::string &t) { entered = t; entries++; });
    frame();
    frame();
}

static void type(const char *text)
{
    SDL_Event event = {};
    event.type = SDL_TEXTINPUT;
    snprintf(event.text.text, sizeof event.text.text, "%s", text);
    CHECK_EQUAL(ui_event(&event), 1);
    frame();
}

static void test_text_entry()
{
    const std::string dot = "\xe2\x80\xa2";
    test_start();
    entries = 0;
    fake_plane = FakePlane();
    open_menu();

    enter("Kris", 10, false); // a keyboard
    CHECK(on_screen("Title") && on_screen("Kris"));
    type("\xc3\xa9");
    press(67);
    press(67);
    type("\xf0\x9f\x8e\xae");
    type("abcdef"); // five units are left for it
    CHECK(on_screen("Kri\xf0\x9f\x8e\xae" "abcde"));
    press(67);
    press(KEY_ENTER);
    CHECK_EQUAL(entered, "Kri\xf0\x9f\x8e\xae" "abcd");
    CHECK(on_screen(tr(STR_menu_resume)));

    enter("old", 10, true); // a password is not shown
    CHECK(!on_screen("old"));
    type("ab");
    CHECK(on_screen(dot + dot) && !on_screen("ab"));
    press(KEY_ESCAPE);
    CHECK_EQUAL(entered, "(none)");
    enter("x", 10, false);
    tap_text(tr(STR_common_ok));
    CHECK_EQUAL(entered, "x");
    enter("x", 10, false);
    tap_text(tr(STR_common_cancel));
    CHECK_EQUAL(entered, "(none)");
    enter(std::string(300, 'w'), 400, false); // it stays inside its field
    press(KEY_B);
    CHECK_EQUAL(entries, 2);

    // the plane's keyboard
    fake_plane.ready = true;
    enter("Kris", 6, false);
    CHECK_EQUAL(fake_plane.type, 0);
    CHECK_EQUAL(fake_plane.start, "Kris");
    press(KEY_A); // moves on the plane
    CHECK(on_screen("Title"));
    fake_plane.state = 1;
    fake_plane.text = "Kristopher";
    run_for(80);
    frame();
    CHECK_EQUAL(entered, "Kristo");
    CHECK_EQUAL(fake_plane.closed, 1);
    CHECK(!on_screen("Title"));

    enter("secret", 64, true);
    CHECK_EQUAL(fake_plane.type, 1);
    CHECK_EQUAL(fake_plane.start, ""); // it is not given away
    fake_plane.state = 2;
    run_for(80);
    CHECK_EQUAL(entered, "(none)");
    CHECK_EQUAL(fake_plane.closed, 2);
    CHECK(ui_is_open());

    fake_plane.refuses = true; // the plane shows something else: the dialog
    enter("", 10, false);
    type("yes");
    press(KEY_START);
    CHECK_EQUAL(entered, "yes");
    CHECK_EQUAL(fake_plane.closed, 2);
    fake_plane = FakePlane();
}

// Moves to a key of the dialog's keyboard by its row and column and presses it.
// Sideways in a row of letters, where each step is one column.
static void pad_types(int &row, int &column, int to_row, int to_column)
{
    auto rows = [&] { press_times(to_row > row ? KEY_DOWN : KEY_UP, std::abs(to_row - row)); };
    if (row == 4)
        rows();
    press_times(to_column > column ? KEY_RIGHT : KEY_LEFT, std::abs(to_column - column));
    if (row != 4)
        rows();
    row = to_row;
    column = to_column;
    press(KEY_A);
}

// The dialog's own keyboard, with the D-pad and buttons only, and with a finger.
static void test_text_with_pad()
{
    for (const Size &size : sizes) {
        start(size);
        open_menu();
        enter("", 12, false);
        for (const char *text : { "1", "0", "q", "p", "a", "'", "z", "-", "#+=" })
            CHECK(on_screen(text));
        CHECK(on_screen(tr(STR_linux_space)) && on_screen(tr(STR_common_ok)) && on_screen(tr(STR_common_cancel)));
        for (const Drawn &text : drawn)
            CHECK(text.y + text.h <= static_cast<float>(size.turn % 180 ? size.width : size.height));

        int row = 1, column = 0;        // it starts at q
        press(KEY_Y);                   // Shift, for one letter
        CHECK(on_screen("Q"));
        pad_types(row, column, 2, 4);   // G
        CHECK(on_screen("g") && !on_screen("Q"));
        pad_types(row, column, 1, 8);   // o
        pad_types(row, column, 4, 3);   // Space
        pad_types(row, column, 0, 1);   // 2
        CHECK(on_screen("Go 2"));
        press(KEY_X);
        press(KEY_X);
        CHECK(on_screen("Go"));
        pad_types(row, column, 4, 1);   // the signs, and they stay
        CHECK(on_screen("@"));
        pad_types(row, column, 1, 1);   // @
        pad_types(row, column, 1, 0);   // !
        CHECK(on_screen("Go@!"));
        pad_types(row, column, 4, 5);   // the key that deletes
        CHECK(on_screen("Go@"));
        // the wide keys take one step each, and the ends meet
        press(KEY_RIGHT);               // Cancel
        press(KEY_RIGHT);               // OK
        press(KEY_RIGHT);               // Shift
        press(KEY_LEFT);
        press(KEY_A);
        CHECK_EQUAL(entered, "Go@");
        CHECK(ui_is_open() && on_screen(tr(STR_menu_resume)));

        enter("ab", 12, false);
        press(KEY_UP);
        press(KEY_UP);                  // from the numbers to the last row
        press_times(KEY_LEFT, 2);       // Cancel
        press(KEY_A);
        CHECK_EQUAL(entered, "(none)");
        enter("ab", 12, false);
        press(KEY_B);
        CHECK_EQUAL(entered, "(none)");

        enter("ab", 3, false);
        tap_text("p");
        tap_text("p");                  // full
        CHECK(on_screen("abp") && !on_screen("abpp"));
        tap_text(tr(STR_common_ok));
        CHECK_EQUAL(entered, "abp");
    }
}

namespace {
class RowScreen : public Screen {
public:
    RowList rows;
    bool on = false;
    int number = 5, chosen = 1, navigated = 0, custom = 0;
    std::string text = "Dra Sapph";

    RowScreen() { build(); }
    void build()
    {
        rows.clear();
        rows.header("First");
        rows.toggle("Toggle", "What it does, in some more words so that it takes two lines on a narrow display.", on,
                    [this](bool value) { on = value; build(); });
        rows.slider("Slider", "", number, 0, 7, 2, "%", [this](int value) { number = value; build(); });
        rows.choice("Choice", "", { "Zero", "One", "Two" }, chosen, [this](int value) { chosen = value; build(); });
        rows.entry("Entry", "", text, 10, false, [this](const std::string &value) { text = value; build(); });
        rows.nav("Disabled", "", [this] { navigated += 100; });
        rows.disable();
        rows.custom(40, [](const Box &place, bool) { draw_text(place.x, place.y, "Only text", 12, color::TEXT); }, nullptr);
        rows.header("Second");
        rows.custom(60, [](const Box &place, bool) { draw_text(place.x, place.y, "Custom", 12, color::TEXT); },
                    [this] { custom++; }, [this](int direction) { custom += direction * 10; });
        for (int i = 0; i < 12; i++)
            rows.nav("Row " + std::to_string(i), "Text", [this] { navigated++; }, i == 0 ? "Value" : "");
    }
    void draw(float width, float height) override
    {
        rows.draw(scaffold(width, height, "Rows", "SUBTITLE", default_hints(), [this] { ui_pop(this); }));
    }
    void key(int code, bool down) override
    {
        if (down && rows.key(code) == MenuCursor::CANCEL)
            ui_pop(this);
    }
};
}

static void test_row_list()
{
    for (const Size &size : sizes) {
        start(size);
        auto owned = std::make_unique<RowScreen>();
        RowScreen &screen = *owned;
        ui_push(std::move(owned));
        frame();
        CHECK(on_screen("Rows") && on_screen("SUBTITLE") && on_screen("First") && on_screen("Toggle"));
        press(KEY_A);
        CHECK(screen.on);
        press(KEY_DOWN);
        press(KEY_RIGHT);
        CHECK_EQUAL(screen.number, 7);
        CHECK(on_screen("7%"));
        press(KEY_RIGHT);
        CHECK_EQUAL(screen.number, 7);
        press_times(KEY_LEFT, 6);
        CHECK_EQUAL(screen.number, 0);
        press(KEY_DOWN);
        press(KEY_A);
        frame();
        CHECK(on_screen("Zero") && on_screen("Two"));
        press(KEY_DOWN);
        press(KEY_A);
        frame();
        CHECK_EQUAL(screen.chosen, 2);
        CHECK(on_screen("Two") && !on_screen("Zero"));
        press(KEY_A);
        press(KEY_UP);
        press(KEY_B); // no change
        CHECK_EQUAL(screen.chosen, 2);
        press(KEY_DOWN);
        press(KEY_A);
        type("!");
        press(KEY_ENTER);
        CHECK_EQUAL(screen.text, "Dra Sapph!");
        press(KEY_DOWN);
        press(KEY_A);
        CHECK_EQUAL(screen.navigated, 0);
        press(KEY_DOWN); // past the row that only shows something
        press(KEY_A);
        press(KEY_RIGHT);
        CHECK_EQUAL(screen.custom, 11);
        for (int i = 0; i < 12; i++) {
            press(KEY_DOWN);
            CHECK(on_screen("Row " + std::to_string(i)));
            press(KEY_A);
        }
        CHECK_EQUAL(screen.navigated, 12);
        CHECK_EQUAL(screen.rows.selected(), 17);
        press_times(KEY_UP, 30);
        CHECK(on_screen("First") && on_screen("Toggle")); // with its header
        CHECK_EQUAL(screen.rows.selected(), 0);
        tap_text("Toggle");
        CHECK(!screen.on);
        tap(20, 20);
        CHECK(!ui_is_open());
    }

    // the buttons of a slider
    test_start();
    auto owned = std::make_unique<RowScreen>();
    RowScreen &screen = *owned;
    ui_push(std::move(owned));
    frame();
    const Drawn value = *find_text("5%");
    tap(value.x - dp(28), value.y);
    CHECK_EQUAL(screen.number, 3);
    tap(value.x + value.w + dp(38), value.y);
    CHECK_EQUAL(screen.number, 5);
    ui_message("Something happened");
    frame();
    CHECK(on_screen("Something happened"));
    CHECK(ui_next_ms() > 1000);
    run_for(2700);
    CHECK(!on_screen("Something happened"));
}

class ParagraphScreen : public Screen {
public:
    std::string text;
    float room = 0;
    void draw(float, float) override { draw_paragraph(20, 20, room, text, 13, color::TEXT); }
    void key(int, bool) override { }
};

static std::string first_letter(const std::string &text)
{
    size_t end = 1;
    while (end < text.size() && (text[end] & 0xc0) == 0x80)
        end++;
    return text.substr(0, end);
}

// Chinese has no blanks: its lines end where they are full, and none begins
// with a full stop.
static void test_paragraph()
{
    test_start();
    auto page = std::make_unique<ParagraphScreen>();
    ParagraphScreen *screen = page.get();
    ui_push(std::move(page));
    // "在游戏 ROM 所在文件夹时，也可访问。" twice
    const std::string sentence = "\xe5\x9c\xa8\xe6\xb8\xb8\xe6\x88\x8f ROM \xe6\x89\x80\xe5\x9c\xa8\xe6\x96\x87"
        "\xe4\xbb\xb6\xe5\xa4\xb9\xe6\x97\xb6\xef\xbc\x8c\xe4\xb9\x9f\xe5\x8f\xaf\xe8\xae\xbf\xe9\x97\xae"
        "\xe3\x80\x82";
    screen->text = sentence + sentence;
    for (float room = 60; room < 330; room += 7) {
        screen->room = room;
        frame();
        std::string all;
        for (size_t i = 0; i < drawn.size(); i++) {
            all += drawn[i].text;
            CHECK(drawn[i].x + drawn[i].w <= 20 + room + 0.5f);
            const std::string first = first_letter(drawn[i].text);
            CHECK(first != "\xe3\x80\x82" && first != "\xef\xbc\x8c");
            // full but for what may not be split: "ROM", or a letter with its mark
            if (i + 1 < drawn.size())
                CHECK(drawn[i].w > room - 58);
        }
        std::string whole = screen->text;
        for (std::string *text : { &all, &whole })
            text->erase(std::remove(text->begin(), text->end(), ' '), text->end());
        CHECK_EQUAL(all, whole);
    }
    // English is as before
    screen->text = "one two, three";
    screen->room = 75;
    frame();
    CHECK(drawn.size() >= 2 && drawn[0].text.substr(0, 3) == "one");
}

static void test_choice()
{
    test_start(480, 320); // more than fits
    open_menu();
    std::vector<std::string> options;
    for (int i = 0; i < 20; i++)
        options.push_back("Option " + std::to_string(i));
    int chosen = -1;
    ui_choice("Title", options, 15, [&](int i) { chosen = i; });
    frame();
    CHECK(on_screen("Option 15"));
    for (int i = 14; i >= 0; i--) {
        press(KEY_UP);
        CHECK(on_screen("Option " + std::to_string(i)));
    }
    tap_text("Option 1");
    CHECK_EQUAL(chosen, 1);
    CHECK(!on_screen("Title"));
    ui_choice("Title", options, 15, [&](int i) { chosen = i; });
    frame();
    tap(3, 3);
    CHECK_EQUAL(chosen, 1);
    CHECK(!on_screen("Title") && ui_is_open());
}

static void test_texts()
{
    CHECK_EQUAL(format_text("%1$d/%2$d", { 3, 40 }), "3/40");
    CHECK_EQUAL(format_text("%2$s, %1$s", { "a", std::string("b") }), "b, a");
    CHECK_EQUAL(format_text("%.2fx", { 1.5 }), "1.50x");
    CHECK_EQUAL(format_text("%05.1f%%/%05.1f%%", { 9.25, 100.0 }), "009.2%/100.0%");
    CHECK_EQUAL(format_text("100% %", { }), "100% %");
    CHECK_EQUAL(format_text("%3$s", { "a" }), "%3$s");
    CHECK_EQUAL(format_text("%1$s", { "%2$s" }), "%2$s");
    if (tr_is_chinese())
        CHECK_EQUAL(tr(STR_menu_resume), "\xe7\xbb\xa7\xe7\xbb\xad");
    else
        CHECK_EQUAL(tr(STR_menu_resume), "Resume");
    CHECK_EQUAL(trn(PLURAL_achievements_points_casual, 1, 1).substr(0, 2), "1 ");
    if (!tr_is_chinese()) {
        CHECK(trn(PLURAL_achievements_points_casual, 1, 1).find("point ") != std::string::npos);
        CHECK(trn(PLURAL_achievements_points_casual, 0, 0).find("points ") != std::string::npos);
    }
    for (int i = 0; i < STR_COUNT; i++)
        CHECK(tr(static_cast<string_id_t>(i)) != nullptr);
}

int main()
{
    if (SDL_Init(SDL_INIT_VIDEO) != 0) {
        std::cerr << SDL_GetError() << "\n";
        return 1;
    }
    for (auto test : { test_texts, test_rows, test_layout_row, test_actions, test_icon, test_confirm, test_held_keys, test_touch, test_mouse, test_context,
                       test_text_entry, test_text_with_pad, test_row_list, test_paragraph, test_choice })
        test();
    test_stop();
    SDL_Quit();
    return check_result("menu");
}
