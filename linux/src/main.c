#include <errno.h>
#include <pthread.h>
#include <semaphore.h>
#include <signal.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include "seedless.h"

/* Three threads: this one has the window, the pads and the keys; the game runs
 * in its own; and a guard watches this one, which can stand still for as long
 * as the display does not take a frame. */

#ifndef SEEDLESS_DATA_DIR
#define SEEDLESS_DATA_DIR "/usr/share/seedlessds"
#endif
#define STORAGE "/storage"
#define SETTINGS_VERSION 111u   /* the versionCode of 1.0.1 */
#define QUICK_SLOT 8
#define LAYOUTS 5

#define INPUT_WAIT_MS 4
#define LOADING_FRAME_MS 16
#define RUMBLE_MS 50
#define GUARD_MS 50
/* a frame that waits this long: the Quick Menu is open over the game */
#define SWAP_BLOCKED_MS 200
#define STOP_STUCK_MS 1500
/* Thimsy ends a game that is still there 5 seconds after SIGTERM. */
#define STOP_MS 4300
#define STOP_STATE_MS 2000
#define STOP_REPEAT_MS 500

/* the core's (hires_runtime.h, threads.c, crash_report_stub.c) */
void recon_set_scale(unsigned scale, int native);
void recon_drs_set(unsigned enabled, unsigned floor);
extern void (*recon_present_flip_hook)(const void *page, unsigned index);
void recon_crash_install(void);
void recon_crash_rom(const char *name);

typedef struct {
    nds_t *core;
    config_t config;
    saves_t saves;
    input_t input;
    nds_input_t sent;
    video_t video;
    char rom[PATH_MAX];
    char game[NAME_MAX + 1];    /* the file name without its extension */
    int fast_forward;
    pthread_t player;
    atomic_int loaded;          /* what nds_load_rom() returned */
    atomic_int ended;           /* the game's thread is done */
    atomic_int playing;         /* the game has drawn */
    atomic_int stopping;        /* somebody is in stop_game() */
    atomic_int stopped;         /* the saves are on the card */
    atomic_llong swap_began;    /* 0 while no frame waits for the display */
    pthread_mutex_t pause_lock;
    int paused;                 /* by the guard */
} app_t;

static app_t app;
static sem_t wake;              /* a new frame, or the end */
static atomic_int stop_asked;

void ui_open(void)
{
}

void ui_frame(void)
{
}

static int64_t now_ms(void)
{
    struct timespec now;
    clock_gettime(CLOCK_MONOTONIC, &now);
    return (int64_t)now.tv_sec * 1000 + now.tv_nsec / 1000000;
}

static void sleep_ms(int ms)
{
    const struct timespec time = { .tv_sec = ms / 1000, .tv_nsec = ms % 1000 * 1000000L };
    nanosleep(&time, NULL);
}

/* Returns 1 when something woke it. */
static int wait_ms(int ms)
{
    struct timespec until;
    clock_gettime(CLOCK_MONOTONIC, &until);
    until.tv_nsec += ms * 1000000L;
    if (until.tv_nsec >= 1000000000L) {
        until.tv_nsec -= 1000000000L;
        until.tv_sec++;
    }
    return sem_clockwait(&wake, CLOCK_MONOTONIC, &until) == 0;
}

static void wake_up(void)
{
    int waiting = 0;
    if (sem_getvalue(&wake, &waiting) != 0 || waiting <= 0)
        sem_post(&wake);
}

static void on_signal(int signal)
{
    int error = errno;
    (void)signal;
    atomic_store(&stop_asked, 1);
    sem_post(&wake);
    errno = error;
}

/* called by the core for each frame, with its screen lock held */
static void on_frame(const void *page, unsigned index)
{
    (void)page;
    (void)index;
    wake_up();
}

/* --- the game --- */

static void *play(void *argument)
{
    const settings_t *settings = &app.config.current;
    (void)argument;
    /* the app gives this thread Java's highest priority */
    SDL_SetThreadPriority(SDL_THREAD_PRIORITY_HIGH);
    nds_set_firmware_user(app.core, settings->nickname, settings->nickname_units, settings_firmware(settings));
    nds_autosave_interval(app.core, settings_autosave_seconds(settings));
    nds_audio_volume(app.core, settings->volume * 10);
    const nds_rom_open_t open = {
        .path = app.rom,
        .config_bits = settings_pack(settings, app.fast_forward, settings_threads(sysconf(_SC_NPROCESSORS_ONLN))),
        .run_limit_us = (uint64_t)(settings->custom_clock ? settings->custom_clock_time : -1),
        .state_slot = -1,
    };
    atomic_store(&app.loaded, nds_load_rom(app.core, &open));
    atomic_store(&app.ended, 1);
    wake_up();
    return NULL;
}

/* Ends the game: the core writes the backup memory as it goes. Returns 1 when
 * the game's thread is over, -1 when another thread ends the game. */
static int stop_game(void)
{
    const int64_t began = now_ms();
    int64_t asked = 0;

    if (atomic_exchange(&app.stopping, 1))
        return -1;
    /* a state that was asked for just before */
    while (atomic_load(&app.playing) && !atomic_load(&app.ended) && nds_state_saving(app.core)
           && now_ms() - began < STOP_STATE_MS)
        sleep_ms(5);
    /* The core forgets a request that comes while it starts a game. */
    while (!atomic_load(&app.ended) && now_ms() - began < STOP_MS) {
        if (asked == 0 || now_ms() - asked >= STOP_REPEAT_MS) {
            nds_quit(app.core);
            asked = now_ms();
        }
        sleep_ms(5);
    }
    while (nds_state_saving(app.core) && now_ms() - began < STOP_MS)
        sleep_ms(5);
    saves_sync(&app.saves, app.game, app.config.current.raw_sav);
    if (!atomic_load(&app.ended)) {
        fprintf(stderr, "seedlessds: the game does not end\n");
        return 0;
    }
    atomic_store(&app.stopped, 1);
    fprintf(stderr, "seedlessds: stopped in %d ms\n", (int)(now_ms() - began));
    return 1;
}

/* --- the guard --- */

static void *guard(void *argument)
{
    int64_t stop_seen = 0;
    (void)argument;

    for (;;) {
        sleep_ms(GUARD_MS);
        int64_t now = now_ms(), began = atomic_load(&app.swap_began);
        int blocked = began != 0 && now - began >= SWAP_BLOCKED_MS;

        if (blocked && atomic_load(&app.playing) && !atomic_load(&app.stopping)) {
            pthread_mutex_lock(&app.pause_lock);
            if (!app.paused && atomic_load(&app.swap_began) == began) {
                app.paused = 1;
                nds_pause(app.core, 1);
                fprintf(stderr, "seedlessds: paused\n");
            }
            pthread_mutex_unlock(&app.pause_lock);
        }
        if (atomic_load(&stop_asked)) {
            if (stop_seen == 0)
                stop_seen = now;
            if (blocked || now - stop_seen >= STOP_STUCK_MS) {
                int stopped = stop_game();
                if (stopped >= 0)
                    _exit(stopped ? 0 : 1);
                /* The other thread ends the program, unless the display or a
                 * driver keeps it. */
                while (now_ms() - stop_seen < STOP_MS || !atomic_load(&app.stopped))
                    sleep_ms(GUARD_MS);
                _exit(0);
            }
        }
    }
}

static void show_frame(void)
{
    atomic_store(&app.swap_began, now_ms());
    SDL_GL_SwapWindow(app.video.window);
    atomic_store(&app.swap_began, 0);

    pthread_mutex_lock(&app.pause_lock);
    if (app.paused) {
        app.paused = 0;
        nds_pause(app.core, 0);
        fprintf(stderr, "seedlessds: goes on\n");
    }
    pthread_mutex_unlock(&app.pause_lock);
}

/* --- keys and events --- */

/* KeyMap's functions. They run as the key goes up; only the microphone's noise
 * lasts as long as its key is held. */
static void on_special(void *user, int function, int pressed)
{
    settings_t *settings = &app.config.current;
    int layout;
    (void)user;

    if (function == SPECIAL_MICROPHONE_NOISE) {
        nds_whitenoise(app.core, pressed);
        return;
    }
    if (pressed)
        return;
    switch (function) {
    case SPECIAL_FAST_FORWARD:
        app.fast_forward = !app.fast_forward;
        nds_apply_config(app.core, settings_pack(settings, app.fast_forward,
                                                 settings_threads(sysconf(_SC_NPROCESSORS_ONLN))));
        break;
    case SPECIAL_QUICK_SAVE:
        if (atomic_load(&app.playing))
            nds_state_save(app.core, QUICK_SLOT);
        break;
    case SPECIAL_QUICK_LOAD:
        if (atomic_load(&app.playing))
            nds_state_load(app.core, QUICK_SLOT);
        break;
    case SPECIAL_SWAP_SCREENS:
        settings->swap_screens = !settings->swap_screens;
        video_layout(&app.video, app.core, &app.config);
        break;
    case SPECIAL_SWAP_LAYOUTS:
        layout = settings->layout;
        settings->layout = settings->layout2;
        settings->layout2 = layout;
        video_layout(&app.video, app.core, &app.config);
        break;
    case SPECIAL_CYCLE_LAYOUTS:
        settings->layout = (settings->layout + 1) % LAYOUTS;
        video_layout(&app.video, app.core, &app.config);
        break;
    case SPECIAL_RAPID_FIRE:
        input_rapid_fire(&app.input);
        break;
    default: /* the touch controls, which Linux does not have */
        break;
    }
}

static void handle_events(void)
{
    SDL_Event event;
    int handled = 0;

    while (SDL_PollEvent(&event)) {
        handled = 1;
        if (event.type == SDL_QUIT)
            atomic_store(&stop_asked, 1);
        else if (event.type == SDL_WINDOWEVENT && event.window.event == SDL_WINDOWEVENT_SIZE_CHANGED) {
            if (video_resized(&app.video))
                video_layout(&app.video, app.core, &app.config);
        } else {
            input_event(&app.input, &event, &app.video.screens, app.video.width, app.video.height);
        }
    }
    if (handled) {
        nds_input_t state;
        input_state(&app.input, &state);
        if (memcmp(&state, &app.sent, sizeof state) != 0) {
            app.sent = state;
            nds_input_set(app.core, &state);
        }
    }
}

static void poll_rumble(void)
{
    static int64_t last;
    static int on;
    int64_t now = now_ms();

    if (app.config.current.rumble == 0 || now - last < RUMBLE_MS)
        return;
    last = now;
    int wanted = nds_rumble_state(app.core) != 0;
    if (wanted || on)
        input_rumble(&app.input, wanted);
    on = wanted;
}

static void run(void)
{
    video_draw_black();
    show_frame();
    while (!atomic_load(&stop_asked) && !atomic_load(&app.ended)) {
        handle_events();
        poll_rumble();
        if ((nds_frame_word(app.core) & NDS_FRAME_STATE_MASK) != 0) {
            wait_ms(LOADING_FRAME_MS);
            video_draw_black();
            show_frame();
        } else if (wait_ms(INPUT_WAIT_MS)) {
            /* The request makes the wait return at once when no new frame is
             * there. */
            nds_request_screen_redraw(app.core);
            if (nds_wait_screen_update(app.core) != 1)
                continue;
            ui_frame();
            video_draw(&app.video, app.core, &app.config.current);
            show_frame();
            if (!atomic_exchange(&app.playing, 1))
                fprintf(stderr, "seedlessds: the game runs\n");
        }
    }
}

/* --- start and end --- */

static int find_places(const char *rom)
{
    char home[PATH_MAX - 64], folder[PATH_MAX];
    const char *root = getenv("HOME"), *name;

    if (root == NULL || *root == 0
        || snprintf(home, sizeof home, "%s/.config/seedlessds", root) >= (int)sizeof home) {
        fprintf(stderr, "seedlessds: HOME is not set\n");
        return -1;
    }
    if (rom[0] == '/') {
        if (snprintf(app.rom, sizeof app.rom, "%s", rom) >= (int)sizeof app.rom)
            return -1;
    } else if (getcwd(folder, sizeof folder) == NULL
               || snprintf(app.rom, sizeof app.rom, "%s/%s", folder, rom) >= (int)sizeof app.rom) {
        return -1;
    }
    if (access(app.rom, R_OK) != 0) {
        fprintf(stderr, "seedlessds: cannot read %s: %s\n", app.rom, strerror(errno));
        return -1;
    }
    name = strrchr(app.rom, '/') + 1;
    snprintf(app.game, sizeof app.game, "%s", name);
    char *dot = strrchr(app.game, '.');
    if (dot != NULL)
        *dot = 0;

    if (assets_install(SEEDLESS_DATA_DIR, home) != 0)
        return -1;
    snprintf(folder, sizeof folder, "%s/shared_prefs", home);
    config_load(&app.config, folder, app.game);
    app.fast_forward = app.config.fast_forward;
    setenv("SEEDLESS_ROOT", home, 1);
    return saves_init(&app.saves, home, STORAGE, app.rom, &app.config);
}

static void catch_signals(void)
{
    struct sigaction action = { .sa_handler = on_signal, .sa_flags = SA_RESTART };
    sigemptyset(&action.sa_mask);
    sigaction(SIGTERM, &action, NULL);
    sigaction(SIGINT, &action, NULL);
    sigaction(SIGHUP, &action, NULL);
    signal(SIGPIPE, SIG_IGN);
}

static int start_game(void)
{
    static const nds_platform_t platform_base = { .name = "seedlessds" };
    nds_platform_t platform = platform_base;
    const settings_t *settings = &app.config.current;
    pthread_t guard_thread;

    platform.user = &app.saves;
    platform.files.resolve = saves_resolve;
    platform.audio = audio_callbacks;

    recon_set_scale(settings_scale(settings), 1);
    recon_drs_set(settings->dynamic_resolution && settings->hires_3d, 2);
    app.core = nds_create(&platform, 0, SETTINGS_VERSION);
    if (app.core == NULL)
        return -1;
    recon_present_flip_hook = on_frame;
    nds_apply_config(app.core, settings_pack(settings, app.fast_forward,
                                             settings_threads(sysconf(_SC_NPROCESSORS_ONLN))));
    video_start(&app.video, app.core, settings);
    video_layout(&app.video, app.core, &app.config);
    input_init(&app.input, &app.config.keys, settings->analog_triggers, on_special, NULL);
    input_open_pads(&app.input);
    if (pthread_create(&app.player, NULL, play, NULL) != 0)
        return -1;
    /* Without the guard the game only does not pause. */
    if (pthread_create(&guard_thread, NULL, guard, NULL) == 0)
        pthread_detach(guard_thread);
    return 0;
}

int main(int argc, char **argv)
{
    if (argc != 2) {
        fprintf(stderr, "usage: seedlessds GAME\n");
        return 2;
    }
    setvbuf(stderr, NULL, _IOLBF, 0);
    sem_init(&wake, 0, 0);
    pthread_mutex_init(&app.pause_lock, NULL);
    recon_crash_install();
    catch_signals();
    if (find_places(argv[1]) != 0)
        return 1;
    recon_crash_rom(app.game);

    SDL_SetHint(SDL_HINT_NO_SIGNAL_HANDLERS, "1");
    SDL_SetHint(SDL_HINT_TOUCH_MOUSE_EVENTS, "0");
    if (SDL_Init(SDL_INIT_VIDEO) != 0) {
        fprintf(stderr, "seedlessds: cannot start SDL: %s\n", SDL_GetError());
        return 1;
    }
    if (SDL_InitSubSystem(SDL_INIT_GAMECONTROLLER) != 0)
        fprintf(stderr, "seedlessds: no pads: %s\n", SDL_GetError());
    if (SDL_InitSubSystem(SDL_INIT_AUDIO) != 0)
        fprintf(stderr, "seedlessds: no sound: %s\n", SDL_GetError());
    if (video_open(&app.video) != 0 || start_game() != 0) {
        SDL_Quit();
        return 1;
    }

    run();

    /* The game ended by itself without having run: it did not load. */
    int failed = atomic_load(&app.ended) && atomic_load(&app.loaded) != 1;
    int stopped = stop_game();
    if (stopped < 0) /* the guard ends the program */
        for (;;)
            pause();
    if (stopped == 0)
        _exit(1);
    pthread_join(app.player, NULL);
    if (failed)
        fprintf(stderr, "seedlessds: cannot load %s\n", app.rom);
    input_close(&app.input);
    nds_destroy(app.core);
    video_close(&app.video);
    SDL_Quit();
    return failed;
}
