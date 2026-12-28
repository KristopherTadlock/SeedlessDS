/* SeedlessDS for Linux: one game in one full-screen window.
 *
 * The behaviour follows the Android app's version 1.0.1: its settings files,
 * screen layout, key map and save names. Names in comments such as DsGlView or
 * SaveLocation are the app's classes. */
#ifndef SEEDLESS_H
#define SEEDLESS_H

#include <limits.h>
#include <stddef.h>
#include <stdint.h>

#include <SDL.h>

#include "seedlessds/nds.h"
#include "seedlessds/platform.h"

#ifdef __cplusplus
extern "C" {
#endif

/* --- prefs.c: Android's settings files --- */

typedef enum {
    PREF_INT,
    PREF_LONG,
    PREF_FLOAT,
    PREF_BOOLEAN,
    PREF_STRING,
    PREF_SET,       /* `value` is `count` texts, each with its 0 */
} pref_type_t;

typedef struct {
    const char *name;
    const char *value;
    pref_type_t type;
    size_t count;
} pref_t;

typedef struct {
    char *text;
    pref_t *items;
    size_t count;
} prefs_t;

/* A missing or damaged file gives no values and returns -1; reading goes on
 * with the defaults. Call prefs_free() either way. */
int prefs_load(prefs_t *prefs, const char *path);
void prefs_free(prefs_t *prefs);
int prefs_int(const prefs_t *prefs, const char *name, int fallback);
int64_t prefs_long(const prefs_t *prefs, const char *name, int64_t fallback);
float prefs_float(const prefs_t *prefs, const char *name, float fallback);
int prefs_boolean(const prefs_t *prefs, const char *name, int fallback);
const char *prefs_string(const prefs_t *prefs, const char *name, const char *fallback);

/* Java's String.hashCode() of UTF-8 text. */
int32_t java_hash(const char *text);

#define FILTER_BYTES 128

/* All settings of DsSettings, also those that do nothing here: writing a file
 * must not lose them. */
#define filter_BYTES FILTER_BYTES
#define save_folder_BYTES PATH_MAX
typedef struct {
#define INT(name, field, value) int field;
#define BOOLEAN(name, field, value) int field;
#define FLOAT(name, field, value) float field;
#define LONG(name, field, value) int64_t field;
#define STRING(name, field, value) char field[field##_BYTES];
#define NICKNAME(name, field, value) uint16_t field[NDS_NICKNAME_UNITS]; size_t field##_units;
#include "settings_keys.h"
} settings_t;
#undef filter_BYTES
#undef save_folder_BYTES

/* room for a nickname as UTF-8 */
#define NICKNAME_BYTES (NDS_NICKNAME_UNITS * 3 + 1)

void settings_nickname(const settings_t *settings, char out[NICKNAME_BYTES]);
/* The first NDS_NICKNAME_UNITS UTF-16 units of the name. */
void settings_set_nickname(settings_t *settings, const char *name);
void settings_defaults(settings_t *settings);
/* `settings` holds the values for the keys that the file does not have. */
void settings_read(settings_t *settings, const prefs_t *prefs);
uint64_t settings_pack(const settings_t *settings, int fast_forward, unsigned threads);
uint32_t settings_firmware(const settings_t *settings);
unsigned settings_autosave_seconds(const settings_t *settings);
unsigned settings_scale(const settings_t *settings);
unsigned settings_threads(long processors);

typedef struct {
    float scale;
    float x;
    float y;
} nudge_t;

#define DS_KEYS 12
#define SPECIAL_KEYS 11

/* Android key codes; -1 is none. */
typedef struct {
    int ds[DS_KEYS];
    int special[SPECIAL_KEYS]; /* by function number, 1 to 10 */
} keymap_t;

typedef struct {
    settings_t global;
    settings_t current;     /* global, or this game's own */
    int fast_forward;       /* on from the start */
    char user_folder[16];   /* of a profile, or empty */
    nudge_t top;
    nudge_t bottom;
    keymap_t keys;
    int has_per_game;
    int show_touch;         /* the touch screen is shown in every layout, for the pointer */
    char folder[PATH_MAX];  /* .../shared_prefs */
    char global_file[48];   /* the names of the files in it, without .xml */
    char game_file[48];
} config_t;

/* `folder` is .../shared_prefs, `game` the game's file name without its
 * extension. */
void config_load(config_t *config, const char *folder, const char *game);
/* again after a change of the layout or ctrl_layout.xml, and of keymap.xml */
void config_load_layout(config_t *config);
void config_load_keys(config_t *config);
/* SettingsRepo.saveGlobal() and savePerGame(): the settings count from now on
 * even when the file cannot be written, which returns -1 (ui/model). */
int config_save(config_t *config, int per_game, const settings_t *settings);
/* The game goes back to the global settings. */
int config_clear_per_game(config_t *config);
void keymap_read(keymap_t *map, const prefs_t *prefs);

/* --- layout.c --- */

typedef struct {
    float x, y, w, h;
} rect_t;

/* _DefaultLayout */
enum {
    LAYOUT_SIDE_BY_SIDE,
    LAYOUT_LARGE,
    LAYOUT_VERTICAL,
    LAYOUT_INTEGER, /* drawn like LAYOUT_SIDE_BY_SIDE, as in the app */
    LAYOUT_FULL,
};

/* In pixels from the top left of the picture. A screen that is not shown is
 * empty. The picture is as large as the window, and then turned clockwise. */
typedef struct {
    rect_t top;
    rect_t bottom;
    int turn;               /* 0, 90, 180 or 270 */
    float width, height;    /* of the picture before it is turned */
} screens_t;

/* `top` and `bottom` are the places of the two screens while they are not
 * swapped. Swapped, each screen has the other one's place. */
void layout_screens(const settings_t *settings, const nudge_t *top, const nudge_t *bottom,
                    int width, int height, screens_t *screens);
/* The places are made for one layout. The names of the others' in
 * ctrl_layout.xml begin with this; it is empty for LAYOUT_SIDE_BY_SIDE, which
 * is what Thimsy's layouts are made of. */
const char *layout_places(int layout);
/* One screen alone is to be the touch screen, whatever the settings have. */
void layout_show_touch(settings_t *settings);
/* Whether the settings that layout_screens() uses are the same. */
int layout_same(const settings_t *first, const settings_t *second);
/* How far the picture is turned in a window of this size. */
int layout_turn(const settings_t *settings, int width, int height);
/* A point of the window to one of the picture, which is `width` wide. */
void layout_from_window(int turn, float width, float height, float *x, float *y);
/* two triangles for each screen, the top one first */
void layout_vertices(const screens_t *screens, int width, int height, float vertices[24]);
/* A point of the window. Returns 0 outside the bottom screen. */
int layout_touch(const screens_t *screens, float x, float y, int *touch_x, int *touch_y);
/* A point of the turned picture to one of the window. */
void layout_to_window(const screens_t *screens, float *x, float *y);
/* A dot of the touch screen to a point of the picture before it is turned.
 * Returns 0 while the touch screen is not shown. */
int layout_from_touch(const screens_t *screens, float touch_x, float touch_y, float *x, float *y);

/* --- input.c --- */

#define INPUT_PADS 8

enum {
    SPECIAL_FAST_FORWARD = 1,
    SPECIAL_QUICK_SAVE,
    SPECIAL_QUICK_LOAD,
    SPECIAL_SWAP_SCREENS,
    SPECIAL_SWAP_LAYOUTS,
    SPECIAL_TOUCH_CONTROLS,
    SPECIAL_MICROPHONE_NOISE,
    SPECIAL_CYCLE_LAYOUTS,
    SPECIAL_RAPID_FIRE,
    SPECIAL_PEN,        /* the touch pointer; only Linux has it, the app ignores its key. It has none by default */
};

typedef void (*special_fn)(void *user, int function, int pressed);

typedef struct {
    SDL_GameController *controller;
    SDL_JoystickID id;
    uint32_t elements;  /* bits of input_elements */
    uint32_t ignored;   /* those that were held when a screen closed */
    int16_t stick_x, stick_y;
    int16_t right_x, right_y;
    uint32_t alone;     /* keys that count when they were pressed alone, and were so far */
    int16_t trigger_left, trigger_right;
    int axes_ignored;   /* bits of SDL's axes, until they rest */
} pad_t;

/* The pointer that touches the DS's screen for a pad, a keyboard or a mouse. */
typedef struct {
    int on;                 /* it has the D-pad, the right stick and the lower button of the four */
    float x, y;             /* in dots of the touch screen */
    float nudge_x, nudge_y; /* new presses of the D-pad, one dot each */
    uint32_t keyboard;      /* the first four bits are directions, then the button */
    uint32_t held_ms;       /* how long the D-pad is held */
    uint32_t last;          /* the time of the last step */
    int fresh;              /* a press that no step has seen */
    int touches;            /* what the game gets */
    uint32_t touches_until; /* so long at least */
    int mouse, mouse_moved, mouse_down;
    uint32_t mouse_until;
} pen_t;

typedef struct {
    const keymap_t *map;
    int analog_triggers;
    special_fn special;
    void *user;
    pad_t pads[INPUT_PADS];
    int captured;           /* a screen has the pads and keyboards */
    uint32_t keyboard;      /* DS keys held on keyboards */
    uint8_t held[SDL_NUM_SCANCODES / 8]; /* keys that the game got */
    uint32_t rapid_fire;
    int touching;
    SDL_FingerID finger;
    int touch_x, touch_y;
    pen_t pen;
} input_t;

typedef struct {
    const char *name;   /* SDL's */
    int code;           /* Android's */
} input_element_t;

/* What each part of a pad sends, by position. */
extern const input_element_t input_elements[];
extern const size_t input_element_count;

int input_key_code(SDL_Scancode key);
void input_init(input_t *input, const keymap_t *map, int analog_triggers, special_fn special, void *user);
void input_open_pads(input_t *input);
void input_close(input_t *input);
/* Returns 1 when the state may have changed. */
int input_event(input_t *input, const SDL_Event *event, const screens_t *screens, int width, int height);
void input_state(const input_t *input, nds_input_t *state);
void input_forget_touch(input_t *input);
/* The touch pointer. While it is on, the D-pad and the right stick move it and
 * the lower button of the four touches; the left stick and all other keys stay
 * the game's. A mouse moves it at any time, and it goes some seconds after the
 * mouse rests. A finger on the display goes first. */
void input_pen(input_t *input, int on);
/* Whether it is to be seen, and input_pen_step() to be called. */
int input_pen_shown(const input_t *input);
/* Moves it. `now` is in milliseconds. Returns 1 when the state may have changed. */
int input_pen_step(input_t *input, uint32_t now);
/* `touch_keys` are the DS keys that are held on the touch controls. */
void input_rapid_fire(input_t *input, uint32_t touch_keys);
void input_rumble(input_t *input, int on);
/* While a screen is open, every key goes to ui_key() and the stick to
 * ui_stick(), and the game gets nothing: what is held is let go of. When it
 * closes, keys that are still held count once they are pressed again. A stick
 * or trigger that is held at either moment counts once it has rested. */
void input_capture(input_t *input, int on);

/* --- saves.c --- */

typedef struct {
    char home[PATH_MAX];        /* .../seedlessds, the core's data folder */
    char internal[PATH_MAX];    /* home/user, or a profile's folder in it */
    char target[PATH_MAX];      /* where saves and states go, or empty for `internal` */
} saves_t;

/* Tells a mounted card from an empty folder of its name. Tests replace it. */
extern int (*saves_is_mounted)(const char *folder);

/* `storage` is the folder the cards are mounted in, /storage. */
int saves_init(saves_t *saves, const char *home, const char *storage, const char *rom, const config_t *config);
/* The folder an Android address or path names here. Returns 0 on success. */
int saves_folder(const char *address, const char *storage, char *path, size_t size);
/* nds_platform_files_t.resolve; `user` is the saves_t. */
int saves_resolve(void *user, const char *name, char *path, size_t size);
/* Puts the save on the card before the program ends. */
void saves_sync(const saves_t *saves, const char *game, int raw_sav);
/* A copy under a temporary name that is then renamed: `to` is the old file or
 * the whole new one, never a part. */
int copy_file(const char *from, const char *to);
int make_folders(const char *path);

/* --- assets.c --- */

/* Copies the program's data files into the core's folder as the app does: a
 * filter that is there stays, one of the four other files is replaced when its
 * size differs. Returns 0 when a game can start. */
int assets_install(const char *source, const char *home);

/* --- audio.c --- */

extern const nds_platform_audio_t audio_callbacks;

/* --- video.c --- */

typedef struct {
    SDL_Window *window;
    SDL_GLContext context;
    int width, height;
    unsigned textures[2];
    unsigned buffer;
    unsigned scale;         /* of the textures */
    int textures_16bit;     /* as they are, not as the settings are now */
    int hires_3d;
    screens_t screens;
} video_t;

int video_open(video_t *video);
void video_close(video_t *video);
/* after nds_create() */
void video_start(video_t *video, nds_t *core, const settings_t *settings);
/* after a change of the window or the layout */
void video_layout(video_t *video, nds_t *core, const config_t *config);
/* The same for new places of the screens only: without loading the filter. */
void video_move(video_t *video, const config_t *config);
int video_resized(video_t *video);
void video_draw(video_t *video, nds_t *core);
void video_draw_black(void);
/* after a change of _Hires3D or _GlUse16Bit, while the core stands still */
void video_format(video_t *video, nds_t *core, const settings_t *settings);

#ifdef __cplusplus
}
#endif

#endif
