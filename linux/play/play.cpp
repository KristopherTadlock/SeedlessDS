// The layer over the game: the touch controls, which take several fingers at
// once, and the two small displays of the speed and the resolution. All of it
// is shapes of the one list that ui.cpp draws.
#include "play.h"

#include <algorithm>
#include <string>
#include <vector>

#include "controls.h"
#include "ui.h"
#include "widgets.h"

// the core's (hires_runtime.h)
extern "C" unsigned recon_page_scale(void);

namespace {

constexpr Uint32 HUD_MS = 250, HAPTIC_MS = 18;
constexpr float HAPTIC_STRENGTH = 0.7f;

struct Finger {
    SDL_FingerID id;
    Button button;      // as it was when the finger came down
    bool holds;         // it has not left the button
    uint32_t keys;
};

struct State {
    bool running = false;
    int hide = -1;              // the player's choice, until the program ends
    bool main = false;          // what `controls` was placed for
    ControlLayout layout;
    Controls controls;
    std::vector<Finger> fingers;

    std::string speed, scale;   // the displays' texts
    Uint32 hud_at = 0;
    bool hud_known = false;

    bool haptic_asked = false;
    SDL_Haptic *haptic = nullptr;
};
State state;

bool hidden()
{
    if (state.hide >= 0)
        return state.hide != 0;
    return app_settings()->hide_controls_with_gamepad && SDL_NumJoysticks() > 0;
}

void place()
{
    const screens_t *screens = app_screens();
    state.main = !hidden();
    if (!app_has_touch() || screens->width <= 0) {
        state.controls = Controls();
        return;
    }
    state.controls.place(*app_settings(), state.layout, screens->width, screens->height, state.main, false);
}

// The end of a hold that nobody let go of: only the noise has to stop, and
// nothing is toggled.
void drop(const Finger &finger)
{
    if (finger.holds && finger.button.kind == Button::FUNCTION && finger.button.number == SPECIAL_MICROPHONE_NOISE)
        app_shortcut(SPECIAL_MICROPHONE_NOISE, 0);
}

void update()
{
    place();
    auto gone = [](const Finger &finger) {
        for (const Button &button : state.controls.buttons)
            if (button.kind == finger.button.kind && button.number == finger.button.number)
                return false;
        drop(finger);
        return true;
    };
    state.fingers.erase(std::remove_if(state.fingers.begin(), state.fingers.end(), gone), state.fingers.end());
}

// A pad can come and go while the game runs.
bool controls_visible()
{
    if (!app_has_touch())
        return false;
    if (state.main == hidden())
        update();
    return !state.controls.buttons.empty();
}

// --- the vibrator ---

// Only a motor of the device itself. That of a pad is the game's.
SDL_Haptic *open_haptic()
{
    if (SDL_InitSubSystem(SDL_INIT_HAPTIC) != 0)
        return nullptr;
    for (int i = 0; i < SDL_NumHaptics(); i++) {
        const char *name = SDL_HapticName(i);
        if (name == nullptr || (SDL_strcasestr(name, "vibrator") == nullptr && SDL_strcasestr(name, "haptic") == nullptr))
            continue;
        SDL_Haptic *haptic = SDL_HapticOpen(i);
        if (haptic != nullptr && SDL_HapticRumbleInit(haptic) == 0)
            return haptic;
        if (haptic != nullptr)
            SDL_HapticClose(haptic);
    }
    SDL_QuitSubSystem(SDL_INIT_HAPTIC);
    return nullptr;
}

void vibrate()
{
    if (!app_settings()->haptic_feedback)
        return;
    if (!state.haptic_asked) {
        state.haptic_asked = true;
        state.haptic = open_haptic();
    }
    if (state.haptic != nullptr)
        SDL_HapticRumblePlay(state.haptic, HAPTIC_STRENGTH, HAPTIC_MS);
}

// --- fingers ---

uint32_t held(ControlGroup group)
{
    uint32_t keys = 0;
    for (const Finger &finger : state.fingers)
        if (finger.button.group == group)
            keys |= finger.keys;
    return keys;
}

uint32_t directions(const Button &pad, float x, float y)
{
    return controls_directions(pad.area, x, y, app_settings()->no_diagonals != 0);
}

// Compose lets go of a button when the finger leaves it, with the room that a
// small one has around it.
bool still_on(const Button &button, float x, float y)
{
    const float least = 48 * state.controls.dp * button.scale;
    const Area &a = button.area;
    const float more_x = std::max(least - a.w, 0.0f) / 2, more_y = std::max(least - a.h, 0.0f) / 2;
    return Area{ a.x - more_x, a.y - more_y, a.w + more_x * 2, a.h + more_y * 2 }.has(x, y);
}

bool finger_down(SDL_FingerID id, float x, float y)
{
    const int hit = state.controls.at(x, y);
    if (hit < 0)
        return false;
    const Button button = state.controls.buttons[static_cast<size_t>(hit)];
    Finger finger = { id, button, true, 0 };
    const uint32_t before = held(button.group);
    if (button.kind == Button::DIRECTIONS)
        finger.keys = directions(button, x, y);
    else if (button.kind == Button::KEY)
        finger.keys = 1u << button.number;
    state.fingers.push_back(finger);
    if (button.kind == Button::KEY || button.kind == Button::FUNCTION || (before == 0 && finger.keys != 0))
        vibrate();
    if (button.kind == Button::FUNCTION)
        app_shortcut(button.number, 1);
    return true;
}

// The finger let go of its button, by leaving it or the display.
void let_go(const Button &button, bool on_it)
{
    if (button.kind == Button::FUNCTION)
        app_shortcut(button.number, 0); // as in the app, also when it slid off
    else if (button.kind == Button::MENU && on_it)
        ui_open();
}

int on_event(const SDL_Event *event)
{
    if (event->type != SDL_FINGERDOWN && event->type != SDL_FINGERMOTION && event->type != SDL_FINGERUP)
        return 0;
    const SDL_TouchFingerEvent &touch = event->tfinger;
    auto found = std::find_if(state.fingers.begin(), state.fingers.end(),
                              [&](const Finger &finger) { return finger.id == touch.fingerId; });
    int width, height;
    app_window_size(&width, &height);
    const screens_t *screens = app_screens();
    float x = touch.x * static_cast<float>(width), y = touch.y * static_cast<float>(height);
    layout_from_window(screens->turn, screens->width, screens->height, &x, &y);

    if (event->type == SDL_FINGERDOWN) {
        if (found != state.fingers.end()) { // its end was lost
            drop(*found);
            state.fingers.erase(found);
        }
        return controls_visible() && finger_down(touch.fingerId, x, y);
    }
    if (found == state.fingers.end())
        return 0;
    if (event->type == SDL_FINGERMOTION) {
        if (found->button.kind == Button::DIRECTIONS) {
            const uint32_t before = held(DPAD);
            found->keys = directions(found->button, x, y);
            if (before == 0 && found->keys != 0)
                vibrate();
        } else if (found->holds && !still_on(found->button, x, y)) {
            found->holds = false;
            found->keys = 0;
            const Button button = found->button;
            let_go(button, false); // may change `fingers`
        }
        return 1;
    }
    const Finger finger = *found;
    state.fingers.erase(found);
    if (finger.holds)
        let_go(finger.button, true);
    return 1;
}

// --- drawing ---

void read_hud()
{
    const Uint32 now = SDL_GetTicks();
    if (state.hud_known && static_cast<Sint32>(now - state.hud_at) < 0)
        return;
    state.hud_known = true;
    state.hud_at = now + HUD_MS;
    const settings_t *settings = app_settings();
    state.speed.clear();
    state.scale.clear();
    if (settings->show_fps) {
        const uint32_t word = nds_perf_word(app_core());
        if (word != UINT32_MAX)
            state.speed = trf(STR_performance_percentage_format, (word >> 16) * 0.0625, (word & 0xffff) * 0.0625);
    }
    if (settings->show_scale) {
        const int wanted = settings->hires_3d ? static_cast<int>(app_core_scale()) : 1;
        const int now_drawn = wanted > 1 ? static_cast<int>(recon_page_scale()) : 1;
        state.scale = wanted <= 1 ? std::string(tr(STR_menu_1x))
            : now_drawn >= 1 && now_drawn <= 8 ? trf(STR_menu_x_x, now_drawn, wanted) : trf(STR_menu_x, wanted);
    }
}

void draw_hud(float width)
{
    read_hud();
    auto show = [](float x, const std::string &text, float wide) {
        const float w = wide + dp(14), h = line_height(11, Face::BOLD) + dp(6);
        float y = dp(16);
        // An upright picture has no room beside the menu button: below it then.
        for (const Button &button : state.controls.buttons) {
            const Area &a = button.area;
            if (a.x < x + w && a.x + a.w > x && a.y < y + h && a.y + a.h > y)
                y = a.y + a.h + dp(4);
        }
        fill(x, y, w, h, color::argb(0x8c000000), 7);
        draw_text(x + dp(7), y + dp(3), text, 11, color::WHITE, Face::BOLD);
    };
    if (!state.speed.empty())
        show(dp(90), state.speed, text_width(state.speed, 11, Face::BOLD));
    if (!state.scale.empty()) {
        const float wide = text_width(state.scale, 11, Face::BOLD);
        show(width - dp(90 + 14) - wide, state.scale, wide);
    }
}

int visible()
{
    const settings_t *settings = app_settings();
    return state.running && (settings->show_fps || settings->show_scale || controls_visible());
}

void draw(int width, int)
{
    if (!state.controls.buttons.empty()) {
        uint32_t functions = 0;
        for (const Finger &finger : state.fingers)
            if (finger.holds && finger.button.kind == Button::FUNCTION && finger.button.number > 0
                && finger.button.number < 32)
                functions |= 1u << finger.button.number;
        controls_draw(state.controls, *app_settings(), play_touch_keys(), functions, nullptr);
    }
    if (app_settings()->show_fps || app_settings()->show_scale)
        draw_hud(static_cast<float>(width));
}

int never() { return -1; }

}

extern "C" {
const layer_t play_layer = { visible, draw, on_event, never };

void play_start(void)
{
    state = State();
    state.running = true;
    play_changed();
}

void play_stop(void)
{
    play_release();
    if (state.haptic != nullptr) {
        SDL_HapticClose(state.haptic);
        SDL_QuitSubSystem(SDL_INIT_HAPTIC);
    }
    state = State();
}

void play_changed(void)
{
    if (!state.running)
        return;
    if (app_has_touch())
        state.layout.load(app_prefs_folder(), app_settings()->layout);
    state.hud_known = false;
    update();
}

int play_controls_shown(void) { return !hidden(); }

void play_toggle_controls(void)
{
    state.hide = !hidden();
    if (state.running)
        update();
}

uint32_t play_touch_keys(void)
{
    uint32_t keys = 0;
    for (const Finger &finger : state.fingers)
        keys |= finger.keys;
    return keys;
}

void play_release(void)
{
    const std::vector<Finger> fingers = std::move(state.fingers);
    state.fingers.clear();
    for (const Finger &finger : fingers)
        drop(finger);
}

int play_turn(void) { return app_screens()->turn; }
}
