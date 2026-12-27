/* The program's screens over the game, for the C side. The screens themselves
 * use screen.h and widgets.h. All of it is for the main thread. */
#ifndef UI_H
#define UI_H

#include <SDL.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Opens the game menu: the Back and Escape keys and the pad's Guide button. A
 * game that is still loading gets it with its first picture. */
void ui_open(void);
void ui_close(void);
int ui_is_open(void);

/* Draws the visible layers (layer.h) and the open screens over the picture,
 * before it is shown. Without any it returns at once. */
void ui_frame(int width, int height);
/* While a screen is open: the milliseconds until it needs another ui_frame(),
 * -1 for never. */
int ui_next_ms(void);
/* An event of the window. Returns 1 when a screen took it. A mouse is a finger
 * here: Thimsy's Mouse Mode turns the pad into one and takes its buttons. */
int ui_event(const SDL_Event *event);
/* Where the mouse is, in pixels of the turned picture. Returns 0 while it is
 * not to be seen: before it moves, and when it has rested for a while. */
int ui_mouse_place(float *x, float *y, int *pressed);

/* From input.c while a screen is open: a key as Android's key code, and the
 * left stick from -1 to 1. */
void ui_key(int code, int pressed);
void ui_stick(float x, float y);

/* The finger that is down was for something else, and so was a tap that no
 * screen has had yet. */
void ui_forget_touch(void);

/* before OpenGL goes */
void ui_stop(void);

#ifdef __cplusplus
}
#endif

#endif
