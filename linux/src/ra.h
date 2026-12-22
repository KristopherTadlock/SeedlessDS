/* RetroAchievements: ra/. The functions here are called by the main thread. */
#ifndef RA_H
#define RA_H

#include "app_api.h"
#include "layer.h"

#ifdef __cplusplus
extern "C" {
#endif

void ra_start(const char *rom);     /* once the game runs */
void ra_stop(void);                 /* before the core goes */
/* For each new frame of the game, and now and then while it stands still. */
void ra_frame(void);

/* around states and a reset */
void ra_before_state_load(void);
void ra_after_state_load(int slot);
void ra_after_state_save(int slot);
void ra_state_deleted(int slot);
void ra_after_reset(void);

/* for the menu */
const char *ra_game_title(void);    /* NULL while no game is known */
int ra_has_leaderboards(void);
/* "3/40" of the header. Returns 0 when there is nothing to show. */
int ra_counts(int *earned, int *total);

/* --- the network --- */

/* What rcheevos' client needs, so that a test can answer instead of a server.
 * All three functions are called by one thread, which is not the main one. The
 * text of `request` is only there during the call. */
typedef struct {
    const char *url;
    const char *post;           /* NULL for a GET */
    const char *content_type;
    const char *user_agent;
} ra_request_t;

typedef struct {
    int status;                 /* HTTP's, or 0 when there was no answer */
    const char *body;
    size_t size;
} ra_answer_t;

typedef void (*ra_done_fn)(const ra_answer_t *answer, void *user);

typedef struct {
    /* `done` is called once for each request, by done(). */
    void (*request)(const ra_request_t *request, ra_done_fn done, void *user);
    /* Returns when nothing is under way any more. The callbacks of what was
     * cancelled still run, with status 0. */
    void (*cancel_all)(void);
    /* Runs the callbacks of what is finished, in the caller's thread. */
    void (*done)(void);
} ra_http_t;

/* the one of the program, which the tests replace before ra_start() */
extern const ra_http_t *ra_http;

#ifdef __cplusplus
}
#endif

#endif
