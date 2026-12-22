/* Nothing yet: the part that writes RetroAchievements replaces this file. */
#include "ra.h"

void ra_start(const char *rom) { (void)rom; }
void ra_stop(void) { }
void ra_frame(void) { }
void ra_before_state_load(void) { }
void ra_after_state_load(int slot) { (void)slot; }
void ra_after_state_save(int slot) { (void)slot; }
void ra_state_deleted(int slot) { (void)slot; }
void ra_after_reset(void) { }
const char *ra_game_title(void) { return NULL; }
int ra_has_leaderboards(void) { return 0; }
int ra_counts(int *earned, int *total) { (void)earned; (void)total; return 0; }

const ra_http_t *ra_http;

static int never(void) { return 0; }
static void nothing(int width, int height) { (void)width; (void)height; }
static int no_time(void) { return -1; }

const layer_t ra_layer = { .visible = never, .draw = nothing, .event = NULL, .next_ms = no_time };
