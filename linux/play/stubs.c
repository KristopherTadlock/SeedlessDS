/* Nothing yet: the part that writes the touch controls replaces this file. */
#include "play.h"

void play_start(void) { }
void play_stop(void) { }
void play_changed(void) { }
int play_controls_shown(void) { return 0; }
void play_toggle_controls(void) { }
uint32_t play_touch_keys(void) { return 0; }
void play_release(void) { }
int play_turn(void) { return 0; }

static int never(void) { return 0; }
static void nothing(int width, int height) { (void)width; (void)height; }
static int no_time(void) { return -1; }

const layer_t play_layer = { .visible = never, .draw = nothing, .event = NULL, .next_ms = no_time };
