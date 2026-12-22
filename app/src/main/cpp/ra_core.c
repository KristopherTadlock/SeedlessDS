#include "ra_core.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>
#include <unistd.h>

#include "rc_api_request.h"
#include "rc_client.h"
#include "rc_hash.h"

#define FS "\x1f"

static rc_client_t *client;
static ra_core_callbacks_t call;

/* --- the file to hash, which the app only has as a descriptor --- */

static int hash_fd = -1;
typedef struct { int64_t pos; } reader_t;

static void *reader_open(const char *path) {
    (void)path;
    if (hash_fd < 0) return NULL;
    reader_t *reader = malloc(sizeof *reader);
    if (reader) reader->pos = 0;
    return reader;
}

static void reader_seek(void *handle, int64_t offset, int origin) {
    reader_t *reader = handle;
    if (!reader) return;
    if (origin == SEEK_SET) reader->pos = offset;
    else if (origin == SEEK_CUR) reader->pos += offset;
    else if (origin == SEEK_END) {
        off_t end = hash_fd >= 0 ? lseek(hash_fd, 0, SEEK_END) : 0;
        reader->pos = (int64_t)end + offset;
    }
}

static int64_t reader_tell(void *handle) {
    reader_t *reader = handle;
    return reader ? reader->pos : 0;
}

static size_t reader_read(void *handle, void *buffer, size_t requested) {
    reader_t *reader = handle;
    if (!reader || hash_fd < 0) return 0;
    ssize_t n = pread(hash_fd, buffer, requested, (off_t)reader->pos);
    if (n > 0) reader->pos += n;
    return n > 0 ? (size_t)n : 0;
}

static void reader_close(void *handle) { free(handle); }

static struct rc_hash_filereader reader_functions = {
    .open = reader_open, .seek = reader_seek, .tell = reader_tell, .read = reader_read, .close = reader_close,
};

/* --- lines --- */

static ra_lines_t *new_lines(uint32_t room) {
    ra_lines_t *lines = calloc(1, sizeof *lines);
    if (!lines) return NULL;
    lines->lines = calloc(room ? room : 1, sizeof *lines->lines);
    if (!lines->lines) {
        free(lines);
        return NULL;
    }
    return lines;
}

static void add_line(ra_lines_t *lines, const char *text) {
    char *copy = strdup(text);
    if (copy) lines->lines[lines->count++] = copy;
}

void ra_core_free_lines(ra_lines_t *lines) {
    if (!lines) return;
    for (uint32_t i = 0; i < lines->count; i++) free(lines->lines[i]);
    free(lines->lines);
    free(lines);
}

static const char *or_empty(const char *text) { return text ? text : ""; }

/* --- what the client calls --- */

static uint32_t read_memory(uint32_t address, uint8_t *buffer, uint32_t size, rc_client_t *c) {
    (void)c;
    return call.read_memory(address, buffer, size);
}

typedef struct { rc_client_server_callback_t done; void *data; } handle_t;

static void server_call(const rc_api_request_t *request, rc_client_server_callback_t done, void *data, rc_client_t *c) {
    (void)c;
    handle_t *handle = malloc(sizeof *handle);
    if (handle) {
        handle->done = done;
        handle->data = data;
        if (call.server_call(handle, or_empty(request->url), request->post_data, request->content_type)) return;
        free(handle);
    }
    if (done) done(NULL, data);
}

void ra_core_answer(void *answered, int status, const char *body, size_t size) {
    handle_t *handle = answered;
    if (!handle) return;
    rc_api_server_response_t response;
    memset(&response, 0, sizeof response);
    response.body = body;
    response.body_length = size;
    response.http_status_code = status;
    if (handle->done) handle->done(&response, handle->data);
    free(handle);
}

static void leaderboard_event(const rc_client_event_t *event) {
    int id = 0, tracker = 0, rank = 0, total = 0;
    const char *title = NULL, *value = NULL, *best = NULL;
    switch (event->type) {
        case RC_CLIENT_EVENT_LEADERBOARD_TRACKER_SHOW:
        case RC_CLIENT_EVENT_LEADERBOARD_TRACKER_UPDATE:
            if (event->leaderboard_tracker) {
                tracker = (int)event->leaderboard_tracker->id;
                value = event->leaderboard_tracker->display;
            }
            break;
        case RC_CLIENT_EVENT_LEADERBOARD_TRACKER_HIDE:
            if (event->leaderboard_tracker) tracker = (int)event->leaderboard_tracker->id;
            break;
        case RC_CLIENT_EVENT_LEADERBOARD_STARTED:
        case RC_CLIENT_EVENT_LEADERBOARD_FAILED:
        case RC_CLIENT_EVENT_LEADERBOARD_SUBMITTED:
            if (event->leaderboard) {
                id = (int)event->leaderboard->id;
                title = or_empty(event->leaderboard->title);
                value = event->leaderboard->tracker_value;
            }
            break;
        case RC_CLIENT_EVENT_LEADERBOARD_SCOREBOARD:
            if (event->leaderboard_scoreboard) {
                const rc_client_leaderboard_scoreboard_t *board = event->leaderboard_scoreboard;
                id = (int)board->leaderboard_id;
                rank = (int)board->new_rank;
                total = (int)board->num_entries;
                value = board->submitted_score;
                best = board->best_score;
                const rc_client_leaderboard_t *info = rc_client_get_leaderboard_info(client, board->leaderboard_id);
                if (info) title = info->title;
            }
            break;
        default: break;
    }
    call.leaderboard((int)event->type, id, tracker, rank, total, title, value, best);
}

static void client_event(const rc_client_event_t *event, rc_client_t *c) {
    (void)c;
    switch (event->type) {
        case RC_CLIENT_EVENT_LEADERBOARD_STARTED:
        case RC_CLIENT_EVENT_LEADERBOARD_FAILED:
        case RC_CLIENT_EVENT_LEADERBOARD_SUBMITTED:
        case RC_CLIENT_EVENT_LEADERBOARD_TRACKER_SHOW:
        case RC_CLIENT_EVENT_LEADERBOARD_TRACKER_HIDE:
        case RC_CLIENT_EVENT_LEADERBOARD_TRACKER_UPDATE:
        case RC_CLIENT_EVENT_LEADERBOARD_SCOREBOARD:
            leaderboard_event(event);
            return;
        default: break;
    }
    int id = 0, points = 0;
    const char *title = NULL, *description = NULL, *badge = NULL;
    char url[512];
    if (event->achievement) {
        const rc_client_achievement_t *a = event->achievement;
        id = (int)a->id;
        points = (int)a->points;
        title = or_empty(a->title);
        if (event->type == RC_CLIENT_EVENT_ACHIEVEMENT_PROGRESS_INDICATOR_SHOW ||
            event->type == RC_CLIENT_EVENT_ACHIEVEMENT_PROGRESS_INDICATOR_UPDATE)
            description = a->measured_progress;
        else
            description = or_empty(a->description);
        url[0] = 0;
        rc_client_achievement_get_image_url(a, RC_CLIENT_ACHIEVEMENT_STATE_UNLOCKED, url, sizeof url);
        badge = url;
    } else if (event->server_error) {
        description = or_empty(event->server_error->error_message);
    } else if (event->subset) {
        const rc_client_subset_t *subset = event->subset;
        id = (int)subset->id;
        title = or_empty(subset->title);
        if (subset->badge_url && subset->badge_url[0]) badge = subset->badge_url;
    }
    call.event((int)event->type, id, points, title, description, badge);
}

static void login_done(int result, const char *error, rc_client_t *c, void *user) {
    (void)c; (void)user;
    call.login(result, error);
}

static void load_done(int result, const char *error, rc_client_t *c, void *user) {
    (void)c; (void)user;
    call.load(result, error);
}

static void entries_done(int result, const char *error, rc_client_leaderboard_entry_list_t *list, rc_client_t *c,
                         void *user) {
    (void)c;
    int user_index = -1, total = 0;
    ra_lines_t *lines = NULL;
    if (result == RC_OK && list) {
        user_index = (int)list->user_index;
        total = (int)list->total_entries;
        lines = new_lines(list->num_entries);
        char text[800], picture[512];
        for (uint32_t i = 0; lines && i < list->num_entries; i++) {
            const rc_client_leaderboard_entry_t *e = &list->entries[i];
            picture[0] = 0;
            rc_client_leaderboard_entry_get_user_image_url(e, picture, sizeof picture);
            snprintf(text, sizeof text, "%u" FS "%s" FS "%s" FS "%u" FS "%s", (unsigned)e->rank, or_empty(e->user),
                     e->display, (unsigned)e->index, picture);
            add_line(lines, text);
        }
    }
    call.entries((int)(intptr_t)user, result, user_index, total, lines, error);
    ra_core_free_lines(lines);
    if (list) rc_client_destroy_leaderboard_entry_list(list);
}

/* --- the client --- */

int ra_core_create(const ra_core_callbacks_t *callbacks) {
    if (client) return 1;
    call = *callbacks;
    client = rc_client_create(read_memory, server_call);
    if (!client) return 0;
    rc_client_set_event_handler(client, client_event);
    rc_client_set_hardcore_enabled(client, 0);
    return 1;
}

void ra_core_destroy(void) {
    rc_client_destroy(client);
    client = NULL;
}

int ra_core_exists(void) { return client != NULL; }

void ra_core_set_host(const char *host) {
    if (client) rc_client_set_host(client, or_empty(host));
}

void ra_core_set_toggles(int spectator, int unofficial, int encore) {
    if (!client) return;
    rc_client_set_spectator_mode_enabled(client, spectator ? 1 : 0);
    rc_client_set_unofficial_enabled(client, unofficial ? 1 : 0);
    rc_client_set_encore_mode_enabled(client, encore ? 1 : 0);
}

void ra_core_login_password(const char *user, const char *password) {
    if (client) rc_client_begin_login_with_password(client, user, password, login_done, NULL);
}

void ra_core_login_token(const char *user, const char *token) {
    if (client) rc_client_begin_login_with_token(client, user, token, login_done, NULL);
}

void ra_core_logout(void) {
    if (client) rc_client_logout(client);
}

void ra_core_load_path(uint32_t console, const char *path) {
    if (client) rc_client_begin_identify_and_load_game(client, console, path, NULL, 0, load_done, NULL);
}

void ra_core_load_fd(uint32_t console, int fd) {
    if (!client) return;
    hash_fd = fd;
    rc_hash_init_custom_filereader(&reader_functions);
    rc_client_begin_identify_and_load_game(client, console, "ra:fd", NULL, 0, load_done, NULL);
    rc_hash_init_custom_filereader(NULL);
    hash_fd = -1;
}

void ra_core_load_hash(const char *hash) {
    if (client) rc_client_begin_load_game(client, hash, load_done, NULL);
}

void ra_core_unload(void) {
    if (client) rc_client_unload_game(client);
}

void ra_core_frame(void) {
    if (client) rc_client_do_frame(client);
}

void ra_core_idle(void) {
    if (client) rc_client_idle(client);
}

void ra_core_reset(void) {
    if (client) rc_client_reset(client);
}

/* --- the user and the game --- */

static const rc_client_user_t *user_info(void) { return client ? rc_client_get_user_info(client) : NULL; }

const char *ra_core_token(void) {
    const rc_client_user_t *user = user_info();
    return user ? user->token : NULL;
}

const char *ra_core_username(void) {
    const rc_client_user_t *user = user_info();
    return user ? user->display_name : NULL;
}

uint32_t ra_core_score(void) {
    const rc_client_user_t *user = user_info();
    return user ? user->score_softcore : 0;
}

uint32_t ra_core_hardcore_score(void) {
    const rc_client_user_t *user = user_info();
    return user ? user->score : 0;
}

const char *ra_core_avatar(char *text, size_t size) {
    const rc_client_user_t *user = user_info();
    if (!user) return NULL;
    text[0] = 0;
    rc_client_user_get_image_url(user, text, size);
    return text[0] ? text : NULL;
}

const char *ra_core_rich_presence(char *text, size_t size) {
    return client && rc_client_get_rich_presence_message(client, text, size) ? text : NULL;
}

const char *ra_core_user_agent(char *text, size_t size) {
    if (!client) return NULL;
    rc_client_get_user_agent_clause(client, text, size);
    return text;
}

const char *ra_core_game_summary(char *text, size_t size) {
    const rc_client_game_t *game = client ? rc_client_get_game_info(client) : NULL;
    if (!game || game->id == 0) return NULL;
    rc_client_user_game_summary_t summary;
    memset(&summary, 0, sizeof summary);
    rc_client_get_user_game_summary(client, &summary);
    char icon[256];
    icon[0] = 0;
    rc_client_game_get_image_url(game, icon, sizeof icon);
    snprintf(text, size, "%s" FS "%u" FS "%u" FS "%u" FS "%s", game->title ? game->title : "?", game->id,
             summary.num_core_achievements, summary.num_unlocked_achievements, icon);
    return text;
}

ra_lines_t *ra_core_achievements(int category, int grouping) {
    if (!client) return NULL;
    rc_client_achievement_list_t *list = rc_client_create_achievement_list(client, category, grouping);
    if (!list) return NULL;
    uint32_t total = 0;
    for (uint32_t b = 0; b < list->num_buckets; b++) total += list->buckets[b].num_achievements;
    ra_lines_t *lines = new_lines(total);
    char text[2048], url[512];
    for (uint32_t b = 0; lines && b < list->num_buckets; b++) {
        const rc_client_achievement_bucket_t *bucket = &list->buckets[b];
        for (uint32_t i = 0; i < bucket->num_achievements; i++) {
            const rc_client_achievement_t *a = bucket->achievements[i];
            url[0] = 0;
            rc_client_achievement_get_image_url(a, a->state, url, sizeof url);
            snprintf(text, sizeof text,
                     "%u" FS "%s" FS "%u" FS "%s" FS "%s" FS "%u" FS "%u" FS "%s" FS "%d" FS "%s",
                     (unsigned)bucket->bucket_type, or_empty(bucket->label), (unsigned)a->id, or_empty(a->title),
                     or_empty(a->description), (unsigned)a->points, (unsigned)a->state, a->measured_progress,
                     (int)(a->measured_percent * 100.0f + 0.5f), url);
            add_line(lines, text);
        }
    }
    rc_client_destroy_achievement_list(list);
    return lines;
}

int ra_core_has_leaderboards(void) { return client && rc_client_has_leaderboards(client); }

ra_lines_t *ra_core_leaderboards(int grouping) {
    if (!client) return NULL;
    rc_client_leaderboard_list_t *list = rc_client_create_leaderboard_list(client, grouping);
    if (!list) return NULL;
    uint32_t total = 0;
    for (uint32_t b = 0; b < list->num_buckets; b++) total += list->buckets[b].num_leaderboards;
    ra_lines_t *lines = new_lines(total);
    char text[1024];
    for (uint32_t b = 0; lines && b < list->num_buckets; b++) {
        const rc_client_leaderboard_bucket_t *bucket = &list->buckets[b];
        for (uint32_t i = 0; i < bucket->num_leaderboards; i++) {
            const rc_client_leaderboard_t *board = bucket->leaderboards[i];
            snprintf(text, sizeof text, "%u" FS "%s" FS "%u" FS "%s" FS "%s" FS "%u" FS "%s",
                     (unsigned)bucket->bucket_type, or_empty(bucket->label), (unsigned)board->id,
                     or_empty(board->title), or_empty(board->description), (unsigned)board->state,
                     or_empty(board->tracker_value));
            add_line(lines, text);
        }
    }
    rc_client_destroy_leaderboard_list(list);
    return lines;
}

void ra_core_fetch_entries(uint32_t leaderboard, uint32_t count, int around_user, int nonce) {
    if (!client) return;
    void *user = (void *)(intptr_t)nonce;
    if (around_user)
        rc_client_begin_fetch_leaderboard_entries_around_user(client, leaderboard, count, entries_done, user);
    else
        rc_client_begin_fetch_leaderboard_entries(client, leaderboard, 1u, count, entries_done, user);
}

/* --- progress --- */

size_t ra_core_progress_size(void) { return client ? rc_client_progress_size(client) : 0; }

int ra_core_save_progress(uint8_t *data, size_t size) {
    return client ? rc_client_serialize_progress_sized(client, data, size) : -1;
}

int ra_core_load_progress(const uint8_t *data, size_t size) {
    return client ? rc_client_deserialize_progress_sized(client, data, size) : -1;
}
