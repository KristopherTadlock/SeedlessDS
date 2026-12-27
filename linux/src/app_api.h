/* What the program offers to its screens (ui), to the touch controls (play) and
 * to RetroAchievements (ra). All of it is for the main thread. */
#ifndef APP_API_H
#define APP_API_H

#include "seedless.h"

#ifdef __cplusplus
extern "C" {
#endif

nds_t *app_core(void);
const char *app_rom(void);          /* the game's path */
const char *app_game(void);         /* its file name without the extension */
/* The game has drawn, so the core takes states and resets. */
int app_playing(void);

/* --- settings --- */

/* The game's settings: the global ones while it has none of its own. */
const settings_t *app_settings(void);
const settings_t *app_global_settings(void);
int app_has_per_game(void);
/* Take a copy, change it and give it back: it is written to the game's file or
 * the global one, and what can change in a running game changes at once. The
 * first call with `per_game` gives the game settings of its own. Returns -1
 * when the file cannot be written; the settings count until the program ends. */
int app_save_settings(int per_game, const settings_t *settings);
int app_clear_per_game(void);
/* For a layout, a swap or another change that is made in passing: `change` is
 * called with a copy of the game's settings, which then go to the file that is
 * in use. */
typedef void (*app_change_fn)(settings_t *settings, void *argument);
int app_persist_display(app_change_fn change, void *argument);
/* The internal resolution is another one than the game started with: it counts
 * from the next start on. */
int app_needs_restart(void);
/* the internal resolution that the game started with, 1 to 8 */
unsigned app_core_scale(void);
/* after a change of keymap.xml and of ctrl_layout.xml */
void app_keymap_changed(void);
void app_layout_changed(void);
/* Shows the two screens at other places without writing them to a file. The
 * next app_layout_changed() goes back to what the file has. */
void app_preview_layout(const nudge_t *top, const nudge_t *bottom);

/* --- states --- */

#define STATE_SLOTS 10
#define QUICK_SLOT 8

/* A slot is 0 to 9. A state is written by the core's thread a little later,
 * also while the game is paused. Return 1 when the core took the request. */
int app_state_save(int slot);
int app_state_load(int slot);
int app_state_delete(int slot);
int app_state_exists(int slot);
/* "savestates/<game>_<slot>.dss", where it is or is to be. Returns 0. */
int app_state_path(int slot, char *path, size_t size);

/* --- files --- */

/* The path of "cheats/<game>.dsc" and so on: saves_resolve() of "User/...". */
int app_user_file(const char *name, char *path, size_t size);
/* .../.config/seedlessds and .../shared_prefs, the folder of PrefsFile */
const char *app_home(void);
const char *app_prefs_folder(void);

/* --- the game --- */

void app_reset(void);
void app_exit(void);
int app_lid_closed(void);
void app_set_lid(int closed);

/* The game stands still while anything holds it. */
enum {
    PAUSE_GUARD = 1,    /* the display takes no frames */
    PAUSE_UI = 2,       /* a screen of the program is open */
};
void app_pause(int reason, int on);

/* The screens call these when the first one opens and the last one is gone:
 * the game pauses, its keys are let go of, and the pads belong to the screens. */
void app_screens_opened(void);
void app_screens_closed(void);

/* KeyMap's functions, SPECIAL_... of seedless.h, from a key or a touch button.
 * Changes of the layout are saved. */
void app_shortcut(int function, int pressed);
int app_fast_forward(void);

/* The touch pointer for devices without a touch screen. While it is on the
 * D-pad moves it, and a DS screen that is shown alone is the touch screen. */
int app_pen(void);
void app_set_pen(int on);
/* Where it is, or the mouse on an open screen, in pixels of the turned picture.
 * Returns 0 while there is nothing to be seen. */
int app_pen_place(float *x, float *y, int *pressed);

/* --- the display --- */

int app_has_touch(void);        /* a touch screen is there */
const screens_t *app_screens(void);     /* and how the picture is turned */
void app_window_size(int *width, int *height);
/* Draws the display again soon, for a layer whose picture changed. */
void app_redraw(void);

#ifdef __cplusplus
}
#endif

#endif
