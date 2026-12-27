/* Something that is drawn over the game and may take its touches: the touch
 * controls (play) and the pop-ups of RetroAchievements (ra). A layer that is
 * not visible costs nothing for each frame but the call. */
#ifndef LAYER_H
#define LAYER_H

#include "seedless.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    /* Whether draw() is to be called now. */
    int (*visible)(void);
    /* Draws with ui_list() and the rest of ui/widgets.h, as a screen does: in
     * pixels of the turned picture, which is `width` wide. No OpenGL here. */
    void (*draw)(int width, int height);
    /* An event that no screen took and before the game gets it. Returns 1 to
     * keep it from the game. May be NULL. */
    int (*event)(const SDL_Event *event);
    /* Milliseconds until the picture changes by itself, -1 for never. It only
     * counts while the game stands still; a running game draws anyway. */
    int (*next_ms)(void);
} layer_t;

extern const layer_t play_layer;    /* play/ */
extern const layer_t ra_layer;      /* ra/ */
extern const layer_t pen_layer;     /* play/pen.cpp, over everything else */

#ifdef __cplusplus
}
#endif

#endif
