/* The touch controls and how the picture is turned: play/. All
 * of it is for the main thread. */
#ifndef PLAY_H
#define PLAY_H

#include "app_api.h"
#include "layer.h"

#ifdef __cplusplus
extern "C" {
#endif

void play_start(void);      /* after the window and the settings are there */
void play_stop(void);
/* after a change of the settings, ctrl_layout.xml or the window's size */
void play_changed(void);

/* "Show controls" of the menu */
int play_controls_shown(void);
void play_toggle_controls(void);
/* DS keys held on the touch controls, bits of nds_input_t */
uint32_t play_touch_keys(void);
/* A screen opened: let go of everything. */
void play_release(void);

/* How far the picture is turned, clockwise: 0, 90, 180 or 270 (_RotationMode
 * and the vertical layout). The screens of the program turn with it. */
int play_turn(void);

#ifdef __cplusplus
}
#endif

#endif
