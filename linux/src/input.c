#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "seedless.h"
#include "ui.h"

/* bits of the core's nds_input_t, KeyMap's DS keys */
enum { UP, DOWN, LEFT, RIGHT, A, B, X, Y, L, R, START, SELECT };
#define BIT(key) (1u << (key))
#define RAPID_FIRE_KEYS 0x3f0u /* A, B, X, Y, L and R */

#define HALF_TRAVEL (SDL_JOYSTICK_AXIS_MAX / 2)
#define TRIGGER_LEFT SDL_CONTROLLER_BUTTON_MAX
#define TRIGGER_RIGHT (SDL_CONTROLLER_BUTTON_MAX + 1)
#define TRIGGER_LEFT_CODE 104
#define TRIGGER_RIGHT_CODE 105
#define ACCEPT_CODE 96      /* the lower button of the four touches with the pointer */
#define ENTER_CODE 66
#define PEN_BUTTON BIT(4)   /* in pen_t.keyboard, behind the directions */

/* The pointer: a tap of the D-pad is one dot. Held, it goes on after a moment
 * and gets faster, so that a small button is easy to hit and the whole width
 * takes little more than a second. In dots for each second. */
#define PEN_REPEAT_MS 130
#define PEN_RAMP_MS 600
#define PEN_SLOW 50.0f
#define PEN_FAST 280.0f
#define PEN_STICK 420.0f
#define PEN_STICK_REST 0.18f
#define PEN_STEP_MS 50      /* a longer wait was no movement */
#define PEN_TOUCH_MS 50     /* some frames: a short press has to be seen by the game */
#define PEN_MOUSE_MS 4000

/* The part of the pad and what Android's built-in pad sends from the same
 * place. x is the left button of the four and y the top one. The triggers send
 * their code past half of their travel, as Android's do. With _AnalogTriggers
 * they are L and R too while the key map has nothing for their code. Thimsy's
 * Button Map reads the key map with the same table. */
const input_element_t input_elements[] = {
    { "a", 96 }, { "b", 97 }, { "x", 99 }, { "y", 100 },
    { "leftshoulder", 102 }, { "rightshoulder", 103 },
    { "lefttrigger", TRIGGER_LEFT_CODE }, { "righttrigger", TRIGGER_RIGHT_CODE },
    { "leftstick", 106 }, { "rightstick", 107 },
    { "start", 108 }, { "back", 109 }, { "guide", 110 },
    { "dpup", 19 }, { "dpdown", 20 }, { "dpleft", 21 }, { "dpright", 22 },
};
const size_t input_element_count = sizeof input_elements / sizeof *input_elements;

static const uint8_t element_buttons[] = {
    SDL_CONTROLLER_BUTTON_A, SDL_CONTROLLER_BUTTON_B, SDL_CONTROLLER_BUTTON_X, SDL_CONTROLLER_BUTTON_Y,
    SDL_CONTROLLER_BUTTON_LEFTSHOULDER, SDL_CONTROLLER_BUTTON_RIGHTSHOULDER,
    TRIGGER_LEFT, TRIGGER_RIGHT,
    SDL_CONTROLLER_BUTTON_LEFTSTICK, SDL_CONTROLLER_BUTTON_RIGHTSTICK,
    SDL_CONTROLLER_BUTTON_START, SDL_CONTROLLER_BUTTON_BACK, SDL_CONTROLLER_BUTTON_GUIDE,
    SDL_CONTROLLER_BUTTON_DPAD_UP, SDL_CONTROLLER_BUTTON_DPAD_DOWN,
    SDL_CONTROLLER_BUTTON_DPAD_LEFT, SDL_CONTROLLER_BUTTON_DPAD_RIGHT,
};
_Static_assert(sizeof element_buttons == sizeof input_elements / sizeof *input_elements, "one button for each element");

/* The key code Android gives a key of a keyboard, 0 for one it does not know. */
int input_key_code(SDL_Scancode key)
{
    static const struct {
        uint16_t key, code;
    } others[] = {
        { SDL_SCANCODE_0, 7 }, { SDL_SCANCODE_RETURN, 66 }, { SDL_SCANCODE_ESCAPE, 111 },
        { SDL_SCANCODE_BACKSPACE, 67 }, { SDL_SCANCODE_TAB, 61 }, { SDL_SCANCODE_SPACE, 62 },
        { SDL_SCANCODE_MINUS, 69 }, { SDL_SCANCODE_EQUALS, 70 }, { SDL_SCANCODE_LEFTBRACKET, 71 },
        { SDL_SCANCODE_RIGHTBRACKET, 72 }, { SDL_SCANCODE_BACKSLASH, 73 }, { SDL_SCANCODE_SEMICOLON, 74 },
        { SDL_SCANCODE_APOSTROPHE, 75 }, { SDL_SCANCODE_GRAVE, 68 }, { SDL_SCANCODE_COMMA, 55 },
        { SDL_SCANCODE_PERIOD, 56 }, { SDL_SCANCODE_SLASH, 76 }, { SDL_SCANCODE_CAPSLOCK, 115 },
        { SDL_SCANCODE_INSERT, 124 }, { SDL_SCANCODE_HOME, 122 }, { SDL_SCANCODE_PAGEUP, 92 },
        { SDL_SCANCODE_DELETE, 112 }, { SDL_SCANCODE_END, 123 }, { SDL_SCANCODE_PAGEDOWN, 93 },
        { SDL_SCANCODE_UP, 19 }, { SDL_SCANCODE_DOWN, 20 }, { SDL_SCANCODE_LEFT, 21 }, { SDL_SCANCODE_RIGHT, 22 },
        { SDL_SCANCODE_LCTRL, 113 }, { SDL_SCANCODE_LSHIFT, 59 }, { SDL_SCANCODE_LALT, 57 },
        { SDL_SCANCODE_RCTRL, 114 }, { SDL_SCANCODE_RSHIFT, 60 }, { SDL_SCANCODE_RALT, 58 },
        { SDL_SCANCODE_AC_BACK, 4 },
    };
    if (key >= SDL_SCANCODE_A && key <= SDL_SCANCODE_Z)
        return 29 + (int)(key - SDL_SCANCODE_A);
    if (key >= SDL_SCANCODE_1 && key <= SDL_SCANCODE_9)
        return 8 + (int)(key - SDL_SCANCODE_1);
    if (key >= SDL_SCANCODE_F1 && key <= SDL_SCANCODE_F12)
        return 131 + (int)(key - SDL_SCANCODE_F1);
    for (size_t i = 0; i < sizeof others / sizeof *others; i++)
        if (others[i].key == key)
            return others[i].code;
    return 0;
}

static int ds_key(const keymap_t *map, int code)
{
    for (int key = 0; key < DS_KEYS; key++)
        if (code > 0 && map->ds[key] == code)
            return key;
    return -1;
}

static int is_bound(const keymap_t *map, int code)
{
    for (int function = 1; function < SPECIAL_KEYS; function++)
        if (map->special[function] == code)
            return 1;
    return ds_key(map, code) >= 0;
}

static int function_of(const keymap_t *map, int code)
{
    /* a code of the DS keys never has a function too: keymap_read() */
    for (int function = 1; function < SPECIAL_KEYS; function++)
        if (code > 0 && map->special[function] == code)
            return function;
    return 0;
}

/* Returns 1 for a code that has a function. */
static int special_key(const input_t *input, int code, int pressed)
{
    int function = function_of(input->map, code);
    if (function != 0)
        input->special(input->user, function, pressed);
    return function != 0;
}

/* A key that opens the menu does so only while it has nothing else to do. */
static void game_key(const input_t *input, int code, int pressed, int opens_menu)
{
    if (!special_key(input, code, pressed) && pressed && opens_menu && ds_key(input->map, code) < 0)
        ui_open();
}

/* --- the touch pointer --- */

/* What the pointer takes from the game while it is on, as a bit of
 * pen_t.keyboard. 0 for all other keys. */
static uint32_t pen_bit(const input_t *input, int code)
{
    if (!input->pen.on)
        return 0;
    if (code >= 19 && code <= 22)
        return BIT(code - 19 + UP);
    return code == ACCEPT_CODE || code == ENTER_CODE ? PEN_BUTTON : 0;
}

static void pen_press(pen_t *pen, uint32_t bit)
{
    pen->nudge_x += bit == BIT(LEFT) ? -1 : bit == BIT(RIGHT) ? 1 : 0;
    pen->nudge_y += bit == BIT(UP) ? -1 : bit == BIT(DOWN) ? 1 : 0;
    if (bit == PEN_BUTTON)
        pen->fresh = 1;
}

/* Everything that is held is let go of; it stays where it is. */
static void pen_release(pen_t *pen)
{
    pen->nudge_x = pen->nudge_y = 0;
    pen->keyboard = 0;
    pen->held_ms = 0;
    pen->fresh = pen->touches = 0;
    pen->mouse_down = 0;
}

void input_pen(input_t *input, int on)
{
    pen_t *pen = &input->pen;

    on = on != 0;
    if (pen->on == on)
        return;
    pen_release(pen);
    pen->on = 1;    /* for pen_bit() */
    /* What is held changes its meaning once it is pressed again. */
    for (pad_t *pad = input->pads; pad < input->pads + INPUT_PADS; pad++)
        for (size_t i = 0; i < input_element_count; i++)
            if (pad->elements & BIT(i) && pen_bit(input, input_elements[i].code) != 0)
                pad->ignored |= BIT(i);
    for (int key = 0; key < SDL_NUM_SCANCODES; key++)
        if (pen_bit(input, input_key_code((SDL_Scancode)key)) != 0)
            input->held[key / 8] &= (uint8_t)~(1 << key % 8);
    if (on) {
        /* The game does not hear of its end any more. */
        for (int key = 0; key < DS_KEYS; key++)
            if (pen_bit(input, input->map->ds[key]) != 0)
                input->keyboard &= ~BIT(key);
        if (pen_bit(input, input->map->special[SPECIAL_MICROPHONE_NOISE]) != 0)
            input->special(input->user, SPECIAL_MICROPHONE_NOISE, 0);
    }
    pen->on = on;
}

int input_pen_shown(const input_t *input)
{
    return input->pen.on || input->pen.mouse || input->pen.mouse_moved;
}

static float clamp(float value, float high)
{
    return value < 0 ? 0 : value > high ? high : value;
}

/* What the pads and keyboards hold, and the right stick that is furthest out. */
static uint32_t pen_held(const input_t *input, float *stick_x, float *stick_y)
{
    uint32_t held = input->pen.keyboard;
    int furthest = 0;

    *stick_x = *stick_y = 0;
    for (const pad_t *pad = input->pads; pad < input->pads + INPUT_PADS; pad++) {
        if (pad->controller == NULL)
            continue;
        for (size_t i = 0; i < input_element_count; i++)
            if (pad->elements & ~pad->ignored & BIT(i))
                held |= pen_bit(input, input_elements[i].code);
        int x = pad->axes_ignored & 1 << SDL_CONTROLLER_AXIS_RIGHTX ? 0 : pad->right_x;
        int y = pad->axes_ignored & 1 << SDL_CONTROLLER_AXIS_RIGHTY ? 0 : pad->right_y;
        if (SDL_max(abs(x), abs(y)) > furthest) {
            furthest = SDL_max(abs(x), abs(y));
            *stick_x = (float)x / SDL_JOYSTICK_AXIS_MAX;
            *stick_y = (float)y / SDL_JOYSTICK_AXIS_MAX;
        }
    }
    return held;
}

int input_pen_step(input_t *input, uint32_t now)
{
    pen_t *pen = &input->pen;
    const float before_x = pen->x, before_y = pen->y;
    const int touched = pen->touches, seen = input_pen_shown(input);
    uint32_t held = 0;

    if (pen->mouse_moved) {
        pen->mouse_moved = 0;
        pen->mouse = 1;
        pen->mouse_until = now + PEN_MOUSE_MS;
    } else if (pen->mouse && !pen->mouse_down && (int32_t)(now - pen->mouse_until) >= 0) {
        pen->mouse = 0;
    }
    uint32_t passed = now - pen->last;
    pen->last = now;
    if (passed > PEN_STEP_MS)
        passed = PEN_STEP_MS;

    float x = pen->nudge_x, y = pen->nudge_y;
    const int pressed_now = x != 0 || y != 0;
    pen->nudge_x = pen->nudge_y = 0;
    if (pen->on && !input->captured) {
        float stick_x, stick_y;
        held = pen_held(input, &stick_x, &stick_y);
        float go_x = (float)((held & BIT(RIGHT)) != 0) - (float)((held & BIT(LEFT)) != 0);
        float go_y = (float)((held & BIT(DOWN)) != 0) - (float)((held & BIT(UP)) != 0);
        if (go_x == 0 && go_y == 0) {
            pen->held_ms = 0;
        } else if (!pressed_now || pen->held_ms > 0) {
            pen->held_ms += passed;
            if (pen->held_ms > PEN_REPEAT_MS) {
                float part = (float)(pen->held_ms - PEN_REPEAT_MS) / PEN_RAMP_MS;
                float way = (PEN_SLOW + (PEN_FAST - PEN_SLOW) * (part < 1 ? part : 1)) * (float)passed / 1000;
                if (go_x != 0 && go_y != 0)
                    way *= 0.7071f;
                x += go_x * way;
                y += go_y * way;
            }
        }
        float out = SDL_sqrtf(stick_x * stick_x + stick_y * stick_y);
        if (out > PEN_STICK_REST) {
            /* slow near the middle */
            float part = (SDL_min(out, 1.0f) - PEN_STICK_REST) / (1 - PEN_STICK_REST);
            float way = part * part * PEN_STICK * (float)passed / 1000;
            x += stick_x / out * way;
            y += stick_y / out * way;
        }
    }
    pen->x = clamp(pen->x + x, 255);
    pen->y = clamp(pen->y + y, 191);

    if (pen->fresh) {
        pen->fresh = 0;
        pen->touches = 1;
        pen->touches_until = now + PEN_TOUCH_MS;
    } else if (pen->touches && !pen->mouse_down && !(held & PEN_BUTTON) && (int32_t)(now - pen->touches_until) >= 0) {
        pen->touches = 0;
    }
    return pen->x != before_x || pen->y != before_y || pen->touches != touched || input_pen_shown(input) != seen;
}

/* The mouse moves the pointer as far on the display as it says, to the right of
 * the picture as it is seen. Where SDL has the mouse in the window does not
 * count: the pointer stays on its screen. */
static int mouse_event(input_t *input, const SDL_Event *event, const screens_t *screens)
{
    pen_t *pen = &input->pen;

    if (input->captured)
        return 0;
    if (event->type == SDL_MOUSEMOTION) {
        if (event->motion.which == SDL_TOUCH_MOUSEID)
            return 0;
        if (screens->bottom.w > 0 && screens->bottom.h > 0) {
            pen->x = clamp(pen->x + (float)event->motion.xrel / screens->bottom.w * 256, 255);
            pen->y = clamp(pen->y + (float)event->motion.yrel / screens->bottom.h * 192, 191);
        }
    } else {
        if (event->button.which == SDL_TOUCH_MOUSEID || event->button.button != SDL_BUTTON_LEFT)
            return 0;
        pen->mouse_down = event->button.state == SDL_PRESSED;
        if (pen->mouse_down)
            pen->fresh = 1;
    }
    pen->mouse_moved = 1;
    return 1;
}

/* --- pads --- */

static void add_pad(input_t *input, int device)
{
    pad_t *free_pad = NULL;
    SDL_JoystickID id = SDL_JoystickGetDeviceInstanceID(device);

    if (!SDL_IsGameController(device))
        return;
    for (pad_t *pad = input->pads; pad < input->pads + INPUT_PADS; pad++) {
        if (pad->controller == NULL)
            free_pad = free_pad ? free_pad : pad;
        else if (pad->id == id)
            return;
    }
    if (free_pad == NULL)
        return;
    SDL_GameController *controller = SDL_GameControllerOpen(device);
    if (controller == NULL) {
        fprintf(stderr, "seedlessds: cannot open a pad: %s\n", SDL_GetError());
        return;
    }
    *free_pad = (pad_t){
        .controller = controller,
        .id = SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(controller)),
    };
}

static pad_t *find_pad(input_t *input, SDL_JoystickID id)
{
    for (pad_t *pad = input->pads; pad < input->pads + INPUT_PADS; pad++)
        if (pad->controller != NULL && pad->id == id)
            return pad;
    return NULL;
}

/* What lasts as long as its key is held ends with a pad that goes. */
static void let_go(const input_t *input, const pad_t *pad)
{
    for (size_t i = 0; i < input_element_count; i++)
        if (pad->elements & ~pad->ignored & BIT(i) && input->map->special[SPECIAL_MICROPHONE_NOISE] == input_elements[i].code)
            input->special(input->user, SPECIAL_MICROPHONE_NOISE, 0);
}

/* The keys a pad holds go with it. Their functions do not run. */
static void remove_pad(pad_t *pad)
{
    SDL_GameControllerClose(pad->controller);
    memset(pad, 0, sizeof *pad);
}

/* Thimsy has hotkeys of two buttons, such as both sticks' together, that begin
 * with one of these: the sticks', Select and Guide. */
static int begins_hotkey(int code)
{
    return code == 106 || code == 107 || code == 109 || code == 110;
}

/* So a function on a stick's button, and the pointer on any, counts only when
 * it was pressed without another of them. All other buttons may be held. */
static int counts_alone(int code, int function)
{
    return function == SPECIAL_PEN || (function != 0 && function != SPECIAL_MICROPHONE_NOISE && (code == 106 || code == 107));
}

static void lone_key(const input_t *input, pad_t *pad, size_t element, int function, int pressed)
{
    if (!pressed) {
        if (pad->alone & BIT(element))
            input->special(input->user, function, 0);
        pad->alone &= ~BIT(element);
        return;
    }
    pad->alone |= BIT(element);
    for (size_t i = 0; i < input_element_count; i++)
        if (i != element && pad->elements & BIT(i) && begins_hotkey(input_elements[i].code))
            pad->alone &= ~BIT(element);
}

static void press(input_t *input, pad_t *pad, int button, int pressed)
{
    for (size_t i = 0; i < input_element_count; i++) {
        if (element_buttons[i] != button)
            continue;
        uint32_t elements = pressed ? pad->elements | BIT(i) : pad->elements & ~BIT(i);
        if (elements == pad->elements)
            return;
        pad->elements = elements;
        int ignored = (pad->ignored & BIT(i)) != 0;
        if (!pressed)
            pad->ignored &= ~BIT(i);
        const int code = input_elements[i].code;
        const uint32_t pen = pen_bit(input, code);
        const int function = function_of(input->map, code);
        if (pressed && begins_hotkey(code))
            pad->alone &= BIT(i);
        if (input->captured) {
            ui_key(code, pressed);
        } else if (ignored) {
            continue;
        } else if (pen != 0) {
            if (pressed)
                pen_press(&input->pen, pen);
        } else if (counts_alone(code, function)) {
            lone_key(input, pad, i, function, pressed);
        } else {
            game_key(input, code, pressed, button == SDL_CONTROLLER_BUTTON_GUIDE);
        }
    }
}

static int is_far(int16_t value)
{
    return value < -HALF_TRAVEL || value > HALF_TRAVEL;
}

static int axis_of(const pad_t *pad, int axis, int16_t value)
{
    return pad->axes_ignored & 1 << axis ? 0 : value;
}

/* A screen gets the left stick that is furthest out: another pad that lies
 * there, or a stick that was held as the screen opened, does not count. */
static void move_screen(const input_t *input)
{
    int x = 0, y = 0, furthest = 0;

    for (const pad_t *pad = input->pads; pad < input->pads + INPUT_PADS; pad++) {
        if (pad->controller == NULL)
            continue;
        int pad_x = axis_of(pad, SDL_CONTROLLER_AXIS_LEFTX, pad->stick_x);
        int pad_y = axis_of(pad, SDL_CONTROLLER_AXIS_LEFTY, pad->stick_y);
        int out = SDL_max(abs(pad_x), abs(pad_y));
        if (out > furthest) {
            furthest = out;
            x = pad_x;
            y = pad_y;
        }
    }
    ui_stick((float)x / SDL_JOYSTICK_AXIS_MAX, (float)y / SDL_JOYSTICK_AXIS_MAX);
}

static void move_axis(input_t *input, pad_t *pad, int axis, int16_t value)
{
    if (!is_far(value))
        pad->axes_ignored &= ~(1 << axis);
    switch (axis) {
    case SDL_CONTROLLER_AXIS_LEFTX: pad->stick_x = value; break;
    case SDL_CONTROLLER_AXIS_LEFTY: pad->stick_y = value; break;
    case SDL_CONTROLLER_AXIS_RIGHTX: pad->right_x = value; break;
    case SDL_CONTROLLER_AXIS_RIGHTY: pad->right_y = value; break;
    case SDL_CONTROLLER_AXIS_TRIGGERLEFT:
        pad->trigger_left = value;
        press(input, pad, TRIGGER_LEFT, value > HALF_TRAVEL);
        break;
    case SDL_CONTROLLER_AXIS_TRIGGERRIGHT:
        pad->trigger_right = value;
        press(input, pad, TRIGGER_RIGHT, value > HALF_TRAVEL);
        break;
    default: break;
    }
    if (input->captured && (axis == SDL_CONTROLLER_AXIS_LEFTX || axis == SDL_CONTROLLER_AXIS_LEFTY))
        move_screen(input);
}

static uint32_t pad_keys(const input_t *input, const pad_t *pad)
{
    uint32_t keys = 0, directions = 0;

    for (size_t i = 0; i < input_element_count; i++) {
        if (!(pad->elements & ~pad->ignored & BIT(i)) || pen_bit(input, input_elements[i].code) != 0)
            continue;
        int key = ds_key(input->map, input_elements[i].code);
        if (key >= 0)
            keys |= BIT(key);
        /* The D-pad and the left stick always are the DS's, and the stick
         * rests while the D-pad is held. */
        if (input_elements[i].code >= 19 && input_elements[i].code <= 22)
            directions |= BIT(input_elements[i].code - 19 + UP);
    }
    if (directions == 0) {
        int x = axis_of(pad, SDL_CONTROLLER_AXIS_LEFTX, pad->stick_x);
        int y = axis_of(pad, SDL_CONTROLLER_AXIS_LEFTY, pad->stick_y);
        directions |= x < -HALF_TRAVEL ? BIT(LEFT) : x > HALF_TRAVEL ? BIT(RIGHT) : 0;
        directions |= y < -HALF_TRAVEL ? BIT(UP) : y > HALF_TRAVEL ? BIT(DOWN) : 0;
    }
    if (input->analog_triggers) {
        if (!is_bound(input->map, TRIGGER_LEFT_CODE)
            && axis_of(pad, SDL_CONTROLLER_AXIS_TRIGGERLEFT, pad->trigger_left) > HALF_TRAVEL)
            keys |= BIT(L);
        if (!is_bound(input->map, TRIGGER_RIGHT_CODE)
            && axis_of(pad, SDL_CONTROLLER_AXIS_TRIGGERRIGHT, pad->trigger_right) > HALF_TRAVEL)
            keys |= BIT(R);
    }
    return keys | directions;
}

/* --- everything --- */

void input_init(input_t *input, const keymap_t *map, int analog_triggers, special_fn special, void *user)
{
    memset(input, 0, sizeof *input);
    input->map = map;
    input->analog_triggers = analog_triggers;
    input->special = special;
    input->user = user;
    input->pen.x = 127;
    input->pen.y = 95;
}

void input_open_pads(input_t *input)
{
    for (int device = 0; device < SDL_NumJoysticks(); device++)
        add_pad(input, device);
}

void input_close(input_t *input)
{
    for (pad_t *pad = input->pads; pad < input->pads + INPUT_PADS; pad++)
        if (pad->controller != NULL)
            remove_pad(pad);
}

static int keyboard_event(input_t *input, const SDL_KeyboardEvent *event)
{
    int pressed = event->state == SDL_PRESSED;
    int code = input_key_code(event->keysym.scancode);
    int key = ds_key(input->map, code);
    int scancode = event->keysym.scancode;

    if (code == 0 || event->repeat)
        return 0;
    if (input->captured) {
        ui_key(code, pressed);
        return 0;
    }
    /* A key that was pressed on a screen is let go of there. */
    uint8_t *held = &input->held[scancode / 8], bit = (uint8_t)(1 << scancode % 8);
    if (!pressed && !(*held & bit))
        return 0;
    *held = (uint8_t)(pressed ? *held | bit : *held & ~bit);
    const uint32_t pen = pen_bit(input, code);
    if (pen != 0) {
        input->pen.keyboard = pressed ? input->pen.keyboard | pen : input->pen.keyboard & ~pen;
        if (pressed)
            pen_press(&input->pen, pen);
        return 1;
    }
    if (key >= 0) {
        input->keyboard = pressed ? input->keyboard | BIT(key) : input->keyboard & ~BIT(key);
        return 1;
    }
    game_key(input, code, pressed, scancode == SDL_SCANCODE_AC_BACK || scancode == SDL_SCANCODE_ESCAPE);
    return 0;
}

static int touch_event(input_t *input, const SDL_TouchFingerEvent *event, const screens_t *screens,
                       int width, int height)
{
    int x, y;

    /* the first finger only */
    if (event->type == SDL_FINGERDOWN) {
        if (input->touching != 0)
            return 0;
        input->touching = 1;
        input->finger = event->fingerId;
    } else if (input->touching == 0 || input->finger != event->fingerId) {
        return 0;
    }
    if (event->type == SDL_FINGERUP) {
        input->touching = 0;
        return 1;
    }
    /* Outside the bottom screen the pen stays where it was. */
    if (!layout_touch(screens, event->x * (float)width, event->y * (float)height, &x, &y))
        return 0;
    input->touching = 2;
    input->touch_x = x;
    input->touch_y = y;
    return 1;
}

/* The finger that is down is not the game's. */
void input_forget_touch(input_t *input)
{
    input->touching = 0;
}

int input_event(input_t *input, const SDL_Event *event, const screens_t *screens, int width, int height)
{
    pad_t *pad;

    switch (event->type) {
    case SDL_CONTROLLERDEVICEADDED:
        add_pad(input, event->cdevice.which);
        return 0;
    case SDL_CONTROLLERDEVICEREMOVED:
        pad = find_pad(input, event->cdevice.which);
        if (pad != NULL) {
            let_go(input, pad);
            if (input->captured)
                for (size_t i = 0; i < input_element_count; i++)
                    if (pad->elements & BIT(i))
                        ui_key(input_elements[i].code, 0);
            remove_pad(pad);
            if (input->captured)
                move_screen(input);
        }
        return pad != NULL;
    case SDL_CONTROLLERBUTTONDOWN:
    case SDL_CONTROLLERBUTTONUP:
        pad = find_pad(input, event->cbutton.which);
        /* SDL lets go of the buttons of a pad that is gone: remove_pad() */
        if (pad != NULL && SDL_GameControllerGetAttached(pad->controller))
            press(input, pad, event->cbutton.button, event->cbutton.state == SDL_PRESSED);
        return pad != NULL;
    case SDL_CONTROLLERAXISMOTION:
        pad = find_pad(input, event->caxis.which);
        if (pad != NULL && SDL_GameControllerGetAttached(pad->controller))
            move_axis(input, pad, event->caxis.axis, event->caxis.value);
        return pad != NULL;
    case SDL_KEYDOWN:
    case SDL_KEYUP:
        return keyboard_event(input, &event->key);
    case SDL_FINGERDOWN:
    case SDL_FINGERMOTION:
    case SDL_FINGERUP:
        return touch_event(input, &event->tfinger, screens, width, height);
    case SDL_MOUSEMOTION:
    case SDL_MOUSEBUTTONDOWN:
    case SDL_MOUSEBUTTONUP:
        return mouse_event(input, event, screens);
    default:
        return 0;
    }
}

void input_state(const input_t *input, nds_input_t *state)
{
    memset(state, 0, sizeof *state);
    state->keys = input->keyboard;
    for (const pad_t *pad = input->pads; pad < input->pads + INPUT_PADS; pad++)
        if (pad->controller != NULL)
            state->keys |= pad_keys(input, pad);
    state->keys_mask = input->rapid_fire;
    if (input->touching == 2) {
        state->touch_down = 1;
        state->touch_x = input->touch_x;
        state->touch_y = input->touch_y;
    } else if (input->pen.touches) { /* also while a finger is beside the touch screen */
        state->touch_down = 1;
        state->touch_x = (int)input->pen.x;
        state->touch_y = (int)input->pen.y;
    }
}

void input_capture(input_t *input, int on)
{
    if (on && !input->captured) {
        int noise = input->map->special[SPECIAL_MICROPHONE_NOISE];
        for (int key = 0; key < SDL_NUM_SCANCODES; key++)
            if (input->held[key / 8] & 1 << key % 8 && noise > 0 && input_key_code((SDL_Scancode)key) == noise)
                input->special(input->user, SPECIAL_MICROPHONE_NOISE, 0);
        for (pad_t *pad = input->pads; pad < input->pads + INPUT_PADS; pad++)
            if (pad->controller != NULL)
                let_go(input, pad);
        memset(input->held, 0, sizeof input->held);
        input->keyboard = 0;
        input->touching = 0;
        pen_release(&input->pen);
        input->pen.mouse = input->pen.mouse_moved = 0;
    }
    input->captured = on;
    for (pad_t *pad = input->pads; pad < input->pads + INPUT_PADS; pad++) {
        pad->ignored = pad->elements;
        pad->axes_ignored = is_far(pad->stick_x) << SDL_CONTROLLER_AXIS_LEFTX
            | is_far(pad->stick_y) << SDL_CONTROLLER_AXIS_LEFTY
            | is_far(pad->right_x) << SDL_CONTROLLER_AXIS_RIGHTX
            | is_far(pad->right_y) << SDL_CONTROLLER_AXIS_RIGHTY
            | is_far(pad->trigger_left) << SDL_CONTROLLER_AXIS_TRIGGERLEFT
            | is_far(pad->trigger_right) << SDL_CONTROLLER_AXIS_TRIGGERRIGHT;
    }
}

/* The keys that are held now fire rapidly from here on, or stop to. */
void input_rapid_fire(input_t *input, uint32_t touch_keys)
{
    nds_input_t state;
    input_state(input, &state);
    input->rapid_fire ^= (state.keys | touch_keys) & RAPID_FIRE_KEYS;
}

void input_rumble(input_t *input, int on)
{
    for (pad_t *pad = input->pads; pad < input->pads + INPUT_PADS; pad++)
        if (pad->controller != NULL)
            SDL_GameControllerRumble(pad->controller, on ? 0x8000 : 0, on ? 0x8000 : 0, on ? 120 : 0);
}
