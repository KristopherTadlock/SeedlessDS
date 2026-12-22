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

/* --- main.c --- */

/* The app's own screens (settings, save states, cheats) will start here. Both
 * are empty for now. ui_open() is called for the Back key and for the pad's
 * Guide button, ui_frame() before each frame of the game is drawn. */
void ui_open(void);
void ui_frame(void);

/* --- prefs.c: Android's settings files --- */

typedef enum {
    PREF_INT,
    PREF_LONG,
    PREF_FLOAT,
    PREF_BOOLEAN,
    PREF_STRING,
} pref_type_t;

typedef struct {
    const char *name;
    const char *value;
    pref_type_t type;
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

/* The settings of DsSettings that mean something here. */
typedef struct {
    int frameskip_type;
    int frameskip_value;
    int frameskip_safe;
    int fast_forward_speed;
    int internal_resolution;
    int hires_3d;
    int dynamic_resolution;
    int textures_16bit;
    int disable_edge_marking;
    int fix_main_screen;
    int threaded_3d;
    int blend;
    int sound;
    int audio_latency;
    int volume;
    int microphone;
    int microphone_level;
    uint16_t nickname[NDS_NICKNAME_UNITS];
    size_t nickname_units;
    int language;
    int color;
    int birthday_month;
    int birthday_day;
    int slot2;
    int rtc_system_time;
    int show_fps;
    int autosave_mode;
    int autofire_speed;
    int cheats;
    int lua;
    int raw_sav;
    int backup_in_states;
    int ignore_gamecard_limit;
    int auto_trim;
    int preload_roms;
    int custom_clock;
    int64_t custom_clock_time;
    char filter[128];
    int swap_screens;
    int single_screen;
    int single_bottom;
    int layout;
    int layout2;
    int integer_scale;
    int dual_screen_preset;
    int rumble;
    int analog_triggers;
    int save_location;
    char save_folder[PATH_MAX];
} settings_t;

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
#define SPECIAL_KEYS 10

/* Android key codes; -1 is none. */
typedef struct {
    int ds[DS_KEYS];
    int special[SPECIAL_KEYS]; /* by function number, 1 to 9 */
} keymap_t;

typedef struct {
    settings_t global;
    settings_t current;     /* global, or this game's own */
    int fast_forward;       /* on from the start */
    char user_folder[16];   /* of a profile, or empty */
    nudge_t top;
    nudge_t bottom;
    keymap_t keys;
} config_t;

/* `folder` is .../shared_prefs, `game` the game's file name without its
 * extension. */
void config_load(config_t *config, const char *folder, const char *game);
void keymap_read(keymap_t *map, const prefs_t *prefs);

/* --- layout.c --- */

typedef struct {
    float x, y, w, h;
} rect_t;

/* In window pixels from the top left. A screen that is not shown is empty. */
typedef struct {
    rect_t top;
    rect_t bottom;
} screens_t;

void layout_screens(const settings_t *settings, const nudge_t *top, const nudge_t *bottom,
                    int width, int height, screens_t *screens);
/* two triangles for each screen, the top one first */
void layout_vertices(const screens_t *screens, int width, int height, float vertices[24]);
/* Returns 0 for a point outside the bottom screen. */
int layout_touch(const screens_t *screens, float x, float y, int *touch_x, int *touch_y);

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
};

typedef void (*special_fn)(void *user, int function, int pressed);

typedef struct {
    SDL_GameController *controller;
    SDL_JoystickID id;
    uint32_t elements;  /* bits of input_elements */
    int16_t stick_x, stick_y;
    int16_t trigger_left, trigger_right;
} pad_t;

typedef struct {
    const keymap_t *map;
    int analog_triggers;
    special_fn special;
    void *user;
    pad_t pads[INPUT_PADS];
    uint32_t keyboard;      /* DS keys held on keyboards */
    uint32_t rapid_fire;
    int touching;
    SDL_FingerID finger;
    int touch_x, touch_y;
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
void input_rapid_fire(input_t *input);
void input_rumble(input_t *input, int on);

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
    screens_t screens;
} video_t;

int video_open(video_t *video);
void video_close(video_t *video);
/* after nds_create() */
void video_start(video_t *video, nds_t *core, const settings_t *settings);
/* after a change of the window or the layout */
void video_layout(video_t *video, nds_t *core, const config_t *config);
int video_resized(video_t *video);
void video_draw(video_t *video, nds_t *core, const settings_t *settings);
void video_draw_black(void);

#endif
