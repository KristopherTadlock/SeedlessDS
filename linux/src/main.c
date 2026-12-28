#include <errno.h>
#include <math.h>
#include <pthread.h>
#include <semaphore.h>
#include <signal.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include "app_api.h"
#include "layer.h"
#include "play.h"
#include "ra.h"
#include "ui.h"

/* Three threads: this one has the window, the pads and the keys; the game runs
 * in its own; and a guard watches this one, which can stand still for as long
 * as the display does not take a frame. */

#ifndef SEEDLESS_DATA_DIR
#define SEEDLESS_DATA_DIR "/usr/share/seedlessds"
#endif
#define STORAGE "/storage"
#define SETTINGS_VERSION 111u   /* the versionCode of 1.0.1 */
#define LAYOUTS 5

#define INPUT_WAIT_MS 4
#define MENU_WAIT_MS 8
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
    unsigned started_scale;     /* the internal resolution the core has */
    int started_raw_sav;        /* and the kind of the save */
    int lid;
    int redraw;                 /* an open screen has to be drawn again */
    pthread_t player;
    atomic_int loaded;          /* what nds_load_rom() returned */
    atomic_int ended;           /* the game's thread is done */
    atomic_int playing;         /* the game has drawn */
    atomic_int stopping;        /* somebody is in stop_game() */
    atomic_int stopped;         /* the saves are on the card */
    atomic_llong swap_began;    /* 0 while no frame waits for the display */
    pthread_mutex_t pause_lock;
    atomic_int paused;          /* bits of PAUSE_..., changed with the lock */
    atomic_int load;            /* _CpuLoad */
    atomic_int load_runs;
} app_t;

static app_t app;
static sem_t wake;              /* a new frame, or the end */
static atomic_int stop_asked;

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

static unsigned threads(void)
{
    return settings_threads(sysconf(_SC_NPROCESSORS_ONLN));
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

/* --- pausing --- */

/* Two of its users can hold the game at once, so each has a bit. */
void app_pause(int reason, int on)
{
    pthread_mutex_lock(&app.pause_lock);
    int before = app.paused;
    app.paused = on ? before | reason : before & ~reason;
    if ((before == 0) != (app.paused == 0))
        nds_pause(app.core, app.paused != 0);
    pthread_mutex_unlock(&app.pause_lock);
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
        .config_bits = settings_pack(settings, app.fast_forward, threads()),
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
    /* The core has chosen the file at the start. */
    saves_sync(&app.saves, app.game, app.started_raw_sav);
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
            if (!(app.paused & PAUSE_GUARD) && atomic_load(&app.swap_began) == began) {
                if (app.paused == 0)
                    nds_pause(app.core, 1);
                app.paused |= PAUSE_GUARD;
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

static void forget_touches(void);

static void show_frame(void)
{
    const int64_t began = now_ms();
    atomic_store(&app.swap_began, began);
    SDL_GL_SwapWindow(app.video.window);
    atomic_store(&app.swap_began, 0);
    if (now_ms() - began >= SWAP_BLOCKED_MS)
        forget_touches();

    pthread_mutex_lock(&app.pause_lock);
    if (app.paused & PAUSE_GUARD) {
        app.paused &= ~PAUSE_GUARD;
        if (app.paused == 0)
            nds_pause(app.core, 0);
        fprintf(stderr, "seedlessds: goes on\n");
    }
    pthread_mutex_unlock(&app.pause_lock);
}

/* --- settings --- */

/* _Hires3D and _GlUse16Bit change the format of the core's pictures. The last
 * one is drawn again while a screen is open, so they wait until it closes. */
static void send_config(void)
{
    settings_t settings = app.config.current;
    settings.textures_16bit = app.video.textures_16bit;
    settings.hires_3d = app.video.hires_3d;
    nds_apply_config(app.core, settings_pack(&settings, app.fast_forward, threads()));
}

static void apply_format(void)
{
    if (app.config.current.textures_16bit == app.video.textures_16bit
        && app.config.current.hires_3d == app.video.hires_3d)
        return;
    video_format(&app.video, app.core, &app.config.current);
    send_config();
}

/* EmulatorActivity.startCpuLoad(): work for nothing, which keeps some devices
 * from slowing their processor down. */
static void *load_processor(void *argument)
{
    volatile double number = 0;
    (void)argument;
    for (int load; (load = atomic_load(&app.load)) > 0 && !atomic_load(&app.ended);) {
        if (app.paused == 0) {
            int count = (int)(pow(10, load / 100.0) * 5000);
            for (int i = 0; i < count; i++)
                number = sqrt((number + 1) * 1.0000001);
        }
        sleep_ms(10);
    }
    atomic_store(&app.load_runs, 0);
    return NULL;
}

static void set_load(int load)
{
    pthread_t thread;
    atomic_store(&app.load, load);
    if (load <= 0 || atomic_exchange(&app.load_runs, 1))
        return;
    if (pthread_create(&thread, NULL, load_processor, NULL) == 0)
        pthread_detach(thread);
    else
        atomic_store(&app.load_runs, 0);
}

/* SettingsRepo.applyToCore() and what else can change in a running game */
static void apply_settings(const settings_t *before)
{
    const settings_t *settings = &app.config.current;

    recon_drs_set(settings->dynamic_resolution && settings->hires_3d, 2);
    send_config();
    nds_audio_volume(app.core, settings->volume * 10);
    nds_set_firmware_user(app.core, settings->nickname, settings->nickname_units, settings_firmware(settings));
    nds_autosave_interval(app.core, settings_autosave_seconds(settings));
    app.input.analog_triggers = settings->analog_triggers;
    if (settings->rumble == 0)
        input_rumble(&app.input, 0);
    set_load(settings->cpu_load);
    if (before->layout != settings->layout)
        config_load_layout(&app.config);
    if (!layout_same(before, settings) || strcmp(before->filter, settings->filter) != 0)
        video_layout(&app.video, app.core, &app.config);
    play_changed();
    app.redraw = 1;
    if (!ui_is_open())
        apply_format();
}

const settings_t *app_settings(void) { return &app.config.current; }
const settings_t *app_global_settings(void) { return &app.config.global; }
int app_has_per_game(void) { return app.config.has_per_game; }

int app_save_settings(int per_game, const settings_t *settings)
{
    const settings_t before = app.config.current;
    int result = config_save(&app.config, per_game, settings);
    apply_settings(&before);
    return result;
}

int app_clear_per_game(void)
{
    const settings_t before = app.config.current;
    int result = config_clear_per_game(&app.config);
    apply_settings(&before);
    return result;
}

int app_persist_display(app_change_fn change, void *argument)
{
    settings_t settings = app.config.current;
    change(&settings, argument);
    return app_save_settings(app.config.has_per_game, &settings);
}

int app_needs_restart(void)
{
    const settings_t *settings = &app.config.current;
    return settings->hires_3d && settings_scale(settings) != app.started_scale;
}

unsigned app_core_scale(void) { return app.started_scale; }

void app_keymap_changed(void)
{
    config_load_keys(&app.config);
}

void app_layout_changed(void)
{
    config_load_layout(&app.config);
    video_layout(&app.video, app.core, &app.config);
    play_changed();
    app.redraw = 1;
}

void app_preview_layout(const nudge_t *top, const nudge_t *bottom)
{
    app.config.top = *top;
    app.config.bottom = *bottom;
    video_move(&app.video, &app.config);
    app.redraw = 1;
}

/* --- what the screens ask for --- */

nds_t *app_core(void) { return app.core; }
const char *app_rom(void) { return app.rom; }
const char *app_game(void) { return app.game; }
int app_playing(void) { return atomic_load(&app.playing); }
const char *app_home(void) { return app.saves.home; }
const char *app_prefs_folder(void) { return app.config.folder; }
int app_has_touch(void) { return SDL_GetNumTouchDevices() > 0; }
const screens_t *app_screens(void) { return &app.video.screens; }
void app_redraw(void) { app.redraw = 1; }
int app_lid_closed(void) { return app.lid; }

void app_window_size(int *width, int *height)
{
    *width = app.video.width;
    *height = app.video.height;
}

int app_user_file(const char *name, char *path, size_t size)
{
    char address[PATH_MAX];
    if (snprintf(address, sizeof address, "User/%s", name) >= (int)sizeof address)
        return -1;
    return saves_resolve(&app.saves, address, path, size);
}

int app_state_path(int slot, char *path, size_t size)
{
    char name[NAME_MAX + 32];
    if (slot < 0 || slot >= STATE_SLOTS)
        return -1;
    snprintf(name, sizeof name, "savestates/%s_%d.dss", app.game, slot);
    return app_user_file(name, path, size);
}

int app_state_exists(int slot)
{
    char path[PATH_MAX];
    return app_state_path(slot, path, sizeof path) == 0 && access(path, R_OK) == 0;
}

int app_state_save(int slot)
{
    if (!app_playing() || slot < 0 || slot >= STATE_SLOTS || nds_state_save(app.core, slot) != 0)
        return 0;
    ra_after_state_save(slot);
    return 1;
}

int app_state_load(int slot)
{
    if (!app_playing() || !app_state_exists(slot))
        return 0;
    ra_before_state_load();
    if (nds_state_load(app.core, slot) != 0)
        return 0;
    app.lid = 0; /* the core opens it */
    ra_after_state_load(slot);
    return 1;
}

int app_state_delete(int slot)
{
    char path[PATH_MAX];
    if (app_state_path(slot, path, sizeof path) != 0 || unlink(path) != 0)
        return 0;
    ra_state_deleted(slot);
    return 1;
}

void app_reset(void)
{
    if (!app_playing())
        return;
    nds_reset(app.core);
    ra_after_reset();
    fprintf(stderr, "seedlessds: reset\n");
}

void app_exit(void)
{
    atomic_store(&stop_asked, 1);
}

void app_set_lid(int closed)
{
    app.lid = closed != 0;
    nds_hinge(app.core, app.lid);
}

/* --- keys and events --- */

static void swap_screens(settings_t *settings, void *argument)
{
    (void)argument;
    settings->swap_screens = !settings->swap_screens;
}

static void swap_layouts(settings_t *settings, void *argument)
{
    int layout = settings->layout;
    (void)argument;
    settings->layout = settings->layout2;
    settings->layout2 = layout;
}

static void next_layout(settings_t *settings, void *argument)
{
    (void)argument;
    settings->layout = (settings->layout + 1) % LAYOUTS;
}

/* KeyMap's functions. They run as the key goes up; only the microphone's noise
 * lasts as long as its key is held. */
void app_shortcut(int function, int pressed)
{
    if (function == SPECIAL_MICROPHONE_NOISE) {
        nds_whitenoise(app.core, pressed);
        return;
    }
    if (pressed)
        return;
    switch (function) {
    case SPECIAL_FAST_FORWARD:
        app.fast_forward = !app.fast_forward;
        send_config();
        break;
    case SPECIAL_QUICK_SAVE:
        app_state_save(QUICK_SLOT);
        break;
    case SPECIAL_QUICK_LOAD:
        app_state_load(QUICK_SLOT);
        break;
    case SPECIAL_SWAP_SCREENS:
        app_persist_display(swap_screens, NULL);
        break;
    case SPECIAL_SWAP_LAYOUTS:
        app_persist_display(swap_layouts, NULL);
        break;
    case SPECIAL_TOUCH_CONTROLS:
        play_toggle_controls();
        break;
    case SPECIAL_CYCLE_LAYOUTS:
        app_persist_display(next_layout, NULL);
        break;
    case SPECIAL_RAPID_FIRE:
        input_rapid_fire(&app.input, play_touch_keys());
        break;
    case SPECIAL_PEN:
        app_set_pen(!app_pen());
        break;
    default:
        break;
    }
}

int app_fast_forward(void) { return app.fast_forward; }

/* --- the touch pointer --- */

/* The touch screen has to be there for it, also when the player has chosen to
 * see only the other one. The settings stay, and the screens over the game, one
 * of which moves the DS's, see what is set. */
static void show_pen(void)
{
    const int shown = input_pen_shown(&app.input) && !ui_is_open();
    if (app.config.show_touch == shown)
        return;
    app.config.show_touch = shown;
    if (app.config.current.single_screen)
        video_move(&app.video, &app.config);
}

int app_pen(void) { return app.input.pen.on; }

void app_set_pen(int on)
{
    input_pen(&app.input, on);
    app.redraw = 1;
    fprintf(stderr, "seedlessds: touch pointer %s\n", on ? "on" : "off");
}

int app_pen_place(float *x, float *y, int *pressed)
{
    const pen_t *pen = &app.input.pen;
    if (ui_is_open())
        return ui_mouse_place(x, y, pressed);
    *pressed = pen->touches;
    return input_pen_shown(&app.input) && layout_from_touch(&app.video.screens, pen->x, pen->y, x, y);
}

static void on_special(void *user, int function, int pressed)
{
    (void)user;
    app_shortcut(function, pressed);
}

void app_screens_opened(void)
{
    input_capture(&app.input, 1);
    play_release();
    app_pause(PAUSE_UI, 1);
    app.redraw = 1;
    fprintf(stderr, "seedlessds: menu\n");
}

void app_screens_closed(void)
{
    input_capture(&app.input, 0);
    apply_format();
    app_pause(PAUSE_UI, 0);
    fprintf(stderr, "seedlessds: game\n");
}

static void handle_event(const SDL_Event *event)
{
    if (event->type == SDL_QUIT) {
        atomic_store(&stop_asked, 1);
        return;
    }
    if (event->type == SDL_WINDOWEVENT) {
        if (event->window.event == SDL_WINDOWEVENT_SIZE_CHANGED && video_resized(&app.video)) {
            video_layout(&app.video, app.core, &app.config);
            play_changed();
        }
        app.redraw = 1; /* it may have been covered, too */
        return;
    }
    if (ui_event(event))
        return;
    if (!ui_is_open() && ((ra_layer.event != NULL && ra_layer.event(event))
                          || (play_layer.event != NULL && play_layer.event(event))))
        return;
    input_event(&app.input, event, &app.video.screens, app.video.width, app.video.height);
}

static void send_input(void)
{
    nds_input_t state;

    input_state(&app.input, &state);
    if (ui_is_open())
        memset(&state, 0, sizeof state);
    else
        state.keys |= play_touch_keys();
    if (memcmp(&state, &app.sent, sizeof state) != 0) {
        app.sent = state;
        nds_input_set(app.core, &state);
    }
}

static void handle_events(void)
{
    SDL_Event event;
    int handled = 0;

    while (SDL_PollEvent(&event)) {
        handled = 1;
        handle_event(&event);
    }
    if (input_pen_shown(&app.input))
        handled |= input_pen_step(&app.input, SDL_GetTicks());
    show_pen();
    if (handled)
        send_input();
}

/* What was touched while the display took no frame was Thimsy's Quick Menu: it
 * reads the touch screen without taking it away. A finger that was down before
 * may have been the one on the menu, too. The keys stay: Escape is how the
 * Quick Menu opens the menu of this program. */
static void forget_touches(void)
{
    SDL_PumpEvents();
    SDL_FlushEvents(SDL_FINGERDOWN, SDL_FINGERMOTION);
    ui_forget_touch();
    play_release();
    input_forget_touch(&app.input);
    send_input();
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

/* The picture with what is over it. */
static void draw(void)
{
    video_draw(&app.video, app.core);
    ui_frame(app.video.width, app.video.height);
    show_frame();
}

/* The game stands still. Its last picture stays under the screens, and the
 * display is drawn only when something on it changes. */
static void run_screens(void)
{
    ra_frame();
    if (app.redraw || ui_next_ms() == 0) {
        app.redraw = 0;
        draw();
    } else {
        wait_ms(MENU_WAIT_MS);
    }
}

static void run(void)
{
    video_draw_black();
    show_frame();
    while (!atomic_load(&stop_asked) && !atomic_load(&app.ended)) {
        handle_events();
        if (ui_is_open()) {
            run_screens();
            continue;
        }
        poll_rumble();
        uint32_t word = nds_frame_word(app.core);
        app.lid = (word & NDS_FRAME_LID_CLOSED) != 0;
        if ((word & NDS_FRAME_STATE_MASK) != 0) {
            wait_ms(LOADING_FRAME_MS);
            video_draw_black();
            show_frame();
        } else if (wait_ms(INPUT_WAIT_MS)) {
            /* The request makes the wait return at once when no new frame is
             * there. */
            nds_request_screen_redraw(app.core);
            if (nds_wait_screen_update(app.core) != 1)
                continue;
            ra_frame();
            draw();
            if (!atomic_exchange(&app.playing, 1)) {
                fprintf(stderr, "seedlessds: the game runs\n");
                ra_start(app.rom);
            }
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

    app.started_scale = settings_scale(settings);
    app.started_raw_sav = settings->raw_sav;
    recon_set_scale(app.started_scale, 1);
    recon_drs_set(settings->dynamic_resolution && settings->hires_3d, 2);
    app.core = nds_create(&platform, 0, SETTINGS_VERSION);
    if (app.core == NULL)
        return -1;
    recon_present_flip_hook = on_frame;
    nds_apply_config(app.core, settings_pack(settings, app.fast_forward, threads()));
    video_start(&app.video, app.core, settings);
    video_layout(&app.video, app.core, &app.config);
    input_init(&app.input, &app.config.keys, settings->analog_triggers, on_special, NULL);
    input_open_pads(&app.input);
    play_start();
    set_load(settings->cpu_load);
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
    ra_stop();
    ui_stop();
    play_stop();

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
