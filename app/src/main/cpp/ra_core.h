/* RetroAchievements without Android or Linux in it: rcheevos' client, always
 * softcore ("Casual"), and what both programs want to know of it. The app calls
 * it from ra_client.c (JNI), the Linux program from linux/ra/session.cpp.
 *
 * There is one client. Everything has to be called by one thread, and the
 * callbacks run in it. Texts of a callback are only there during the call. */
#ifndef RA_CORE_H
#define RA_CORE_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* The library of the app exports its JNI functions, not these. */
#define RA_CORE __attribute__((visibility("hidden")))

/* Lines of fields with \x1f between them:
 *   achievements  bucket, its label, id, title, description, points, state,
 *                 progress, percent, picture
 *   leaderboards  bucket, its label, id, title, description, state, tracker
 *   entries       rank, user, value, index, picture */
typedef struct {
    uint32_t count;
    char **lines;
} ra_lines_t;

typedef struct {
    uint32_t (*read_memory)(uint32_t address, uint8_t *buffer, uint32_t size);
    /* ra_core_answer() has to follow, once and later on. Returns 0 when the
     * request cannot be made. */
    int (*server_call)(void *handle, const char *url, const char *post, const char *content_type);
    void (*login)(int result, const char *error);
    void (*load)(int result, const char *error);
    /* type: RC_CLIENT_EVENT_... */
    void (*event)(int type, int id, int points, const char *title, const char *description, const char *badge);
    void (*leaderboard)(int type, int id, int tracker, int rank, int total, const char *title, const char *value,
                        const char *best);
    /* lines: NULL when the server gave none */
    void (*entries)(int nonce, int result, int user_index, int total, const ra_lines_t *lines, const char *error);
} ra_core_callbacks_t;

/* Returns 0 when there is no memory. A second call changes nothing. */
RA_CORE int ra_core_create(const ra_core_callbacks_t *callbacks);
/* Every server_call has to have its answer before. */
RA_CORE void ra_core_destroy(void);
RA_CORE int ra_core_exists(void);

RA_CORE void ra_core_set_host(const char *host);    /* NULL: the real one */
RA_CORE void ra_core_set_toggles(int spectator, int unofficial, int encore);
RA_CORE void ra_core_login_password(const char *user, const char *password);
RA_CORE void ra_core_login_token(const char *user, const char *token);
RA_CORE void ra_core_logout(void);
/* status: HTTP's, or 0 when there was no answer: an unlock is sent again then.
 * RA_CORE_CANCELLED, with a text as the body, gives up. */
#define RA_CORE_CANCELLED (-1)
RA_CORE void ra_core_answer(void *handle, int status, const char *body, size_t size);

RA_CORE void ra_core_load_path(uint32_t console, const char *path);
RA_CORE void ra_core_load_fd(uint32_t console, int fd);
RA_CORE void ra_core_load_hash(const char *hash);
RA_CORE void ra_core_unload(void);
RA_CORE void ra_core_frame(void);
RA_CORE void ra_core_idle(void);
RA_CORE void ra_core_reset(void);

/* NULL or 0 while nobody is signed in */
RA_CORE const char *ra_core_token(void);
RA_CORE const char *ra_core_username(void);
RA_CORE uint32_t ra_core_score(void);
RA_CORE uint32_t ra_core_hardcore_score(void);
/* These return `text`, or NULL when there is nothing. */
RA_CORE const char *ra_core_avatar(char *text, size_t size);
RA_CORE const char *ra_core_rich_presence(char *text, size_t size);
RA_CORE const char *ra_core_user_agent(char *text, size_t size);
/* title, id, achievements, unlocked ones, picture: with \x1f between them */
RA_CORE const char *ra_core_game_summary(char *text, size_t size);

/* For ra_core_free_lines(). NULL while there is no client. */
RA_CORE ra_lines_t *ra_core_achievements(int category, int grouping);
RA_CORE int ra_core_has_leaderboards(void);
RA_CORE ra_lines_t *ra_core_leaderboards(int grouping);
RA_CORE void ra_core_free_lines(ra_lines_t *lines);
/* `nonce` comes back with the entries. */
RA_CORE void ra_core_fetch_entries(uint32_t leaderboard, uint32_t count, int around_user, int nonce);

/* The state of the achievements, for a save state. */
RA_CORE size_t ra_core_progress_size(void);
RA_CORE int ra_core_save_progress(uint8_t *data, size_t size);          /* returns 0 when it worked */
RA_CORE int ra_core_load_progress(const uint8_t *data, size_t size);    /* NULL: starts again */

#ifdef __cplusplus
}
#endif

#endif
