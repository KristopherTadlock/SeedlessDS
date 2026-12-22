/* What the virtual display lacks, for LD_PRELOAD:
 *
 *   FAKE_PAD    a pipe with the lines of a pad that SDL then has:
 *               "button NUMBER 0|1" and "axis NUMBER VALUE", with the numbers
 *               of SDL_GameControllerButton and SDL_GameControllerAxis;
 *               "gone" and "back" take it away and bring it again
 *   FAKE_PLANE  the start of file names for the keyboard of Thimsy's Dual
 *               Screen plane (thimsy/plane.h): NAME.open has its kind and text
 *               while it is shown, and NAME.answer is what the player does:
 *               "commit" and the text in a second line, or "cancel"
 *   SWAP_TIMES  a file that gets two numbers of eight bytes for each frame:
 *               the time, and the processor time of the thread, in ns
 *   SYNC_LOG    a file that gets a line for each fsync(): "main" or "other" for
 *               the thread, and the file's path
 */
#include <dlfcn.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/syscall.h>
#include <time.h>
#include <unistd.h>

#include <SDL.h>

#define EXPORT __attribute__((visibility("default")))

/* --- the pad --- */

static SDL_Joystick *pad;

static void plug_in(void)
{
    int device = SDL_JoystickAttachVirtual(SDL_JOYSTICK_TYPE_GAMECONTROLLER, SDL_CONTROLLER_AXIS_MAX, 15, 0);
    pad = device < 0 ? NULL : SDL_JoystickOpen(device);
    if (pad == NULL) {
        fprintf(stderr, "devices: error: no virtual pad: %s\n", SDL_GetError());
        return;
    }
    SDL_JoystickSetVirtualAxis(pad, SDL_CONTROLLER_AXIS_TRIGGERLEFT, SDL_JOYSTICK_AXIS_MIN);
    SDL_JoystickSetVirtualAxis(pad, SDL_CONTROLLER_AXIS_TRIGGERRIGHT, SDL_JOYSTICK_AXIS_MIN);
}

static void pull_out(void)
{
    SDL_JoystickID id = SDL_JoystickInstanceID(pad);
    for (int device = 0; device < SDL_NumJoysticks(); device++)
        if (SDL_JoystickGetDeviceInstanceID(device) == id) {
            SDL_JoystickDetachVirtual(device);
            break;
        }
    SDL_JoystickClose(pad);
    pad = NULL;
}

/* One line for each call, so that the program gets a press and a release that
 * are in the pipe together as two events. */
static void pad_line(void)
{
    static int file = -2;
    static char text[4096];
    static size_t length;
    char line[64];
    int number, value;

    if (file == -2) {
        const char *name = getenv("FAKE_PAD");
        file = name != NULL ? open(name, O_RDWR | O_NONBLOCK | O_CLOEXEC) : -1;
        if (file >= 0)
            plug_in();
    }
    if (file < 0)
        return;
    if (length < sizeof text) {
        ssize_t got = read(file, text + length, sizeof text - length);
        if (got > 0)
            length += (size_t)got;
    }
    const char *end = memchr(text, '\n', length);
    if (end == NULL)
        return;
    size_t used = (size_t)(end - text) + 1;
    snprintf(line, sizeof line, "%.*s", (int)(used - 1), text);
    memmove(text, text + used, length - used);
    length -= used;

    if (strcmp(line, "back") == 0 && pad == NULL)
        plug_in();
    else if (strcmp(line, "gone") == 0 && pad != NULL)
        pull_out();
    else if (pad != NULL && sscanf(line, "button %d %d", &number, &value) == 2)
        SDL_JoystickSetVirtualButton(pad, number, (Uint8)value);
    else if (pad != NULL && sscanf(line, "axis %d %d", &number, &value) == 2)
        SDL_JoystickSetVirtualAxis(pad, number, (Sint16)value);
    SDL_JoystickUpdate();
}

EXPORT int SDL_PollEvent(SDL_Event *event)
{
    static int (*poll)(SDL_Event *);
    if (poll == NULL)
        poll = (int (*)(SDL_Event *))dlsym(RTLD_NEXT, "SDL_PollEvent");
    pad_line();
    return poll(event);
}

/* --- the plane's keyboard --- */

EXPORT int thimsy_plane_ready(void);
EXPORT int thimsy_plane_osk_open(int type);
EXPORT int thimsy_plane_osk_open_text(int type, const char *text);
EXPORT int thimsy_plane_osk_poll(char *text, unsigned long room);
EXPORT void thimsy_plane_osk_close(void);

static void plane_file(const char *end, char *path, size_t room)
{
    snprintf(path, room, "%s.%s", getenv("FAKE_PLANE"), end);
}

int thimsy_plane_ready(void) { return getenv("FAKE_PLANE") != NULL; }

int thimsy_plane_osk_open_text(int type, const char *text)
{
    char path[4096];
    plane_file("answer", path, sizeof path);
    unlink(path);
    plane_file("open", path, sizeof path);
    FILE *file = fopen(path, "w");
    if (file == NULL)
        return 0;
    fprintf(file, "%d\n%s\n", type, text);
    return fclose(file) == 0;
}

int thimsy_plane_osk_open(int type) { return thimsy_plane_osk_open_text(type, ""); }

int thimsy_plane_osk_poll(char *text, unsigned long room)
{
    char path[4096], answer[16] = "";
    plane_file("open", path, sizeof path);
    if (access(path, F_OK) != 0)
        return -1;
    plane_file("answer", path, sizeof path);
    FILE *file = fopen(path, "r");
    if (file == NULL)
        return 0;
    text[0] = 0;
    if (fgets(answer, sizeof answer, file) != NULL && fgets(text, (int)room, file) != NULL)
        text[strcspn(text, "\n")] = 0;
    fclose(file);
    unlink(path);
    return strncmp(answer, "commit", 6) == 0 ? 1 : 2;
}

void thimsy_plane_osk_close(void)
{
    char path[4096];
    plane_file("open", path, sizeof path);
    unlink(path);
}

/* --- the files --- */

EXPORT int fsync(int fd)
{
    const char *name = getenv("SYNC_LOG");
    if (name != NULL) {
        char link[64], path[4096], line[4200];
        snprintf(link, sizeof link, "/proc/self/fd/%d", fd);
        ssize_t length = readlink(link, path, sizeof path - 1);
        path[length > 0 ? length : 0] = 0;
        int size = snprintf(line, sizeof line, "%s %s\n", gettid() == getpid() ? "main" : "other", path);
        int log = open(name, O_WRONLY | O_CREAT | O_APPEND | O_CLOEXEC, 0644);
        if (log >= 0) {
            if (write(log, line, (size_t)size) != size)
                fprintf(stderr, "devices: error: cannot write %s\n", name);
            close(log);
        }
    }
    return (int)syscall(SYS_fsync, fd);
}

/* --- the frames --- */

static int64_t now(clockid_t clock)
{
    struct timespec time;
    clock_gettime(clock, &time);
    return (int64_t)time.tv_sec * 1000000000 + time.tv_nsec;
}

EXPORT void SDL_GL_SwapWindow(SDL_Window *window)
{
    static void (*swap)(SDL_Window *);
    static int file = -2;

    if (swap == NULL)
        swap = (void (*)(SDL_Window *))dlsym(RTLD_NEXT, "SDL_GL_SwapWindow");
    if (file == -2) {
        const char *name = getenv("SWAP_TIMES");
        file = name != NULL ? open(name, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644) : -1;
    }
    swap(window);
    if (file >= 0) {
        const int64_t times[2] = { now(CLOCK_MONOTONIC), now(CLOCK_THREAD_CPUTIME_ID) };
        if (write(file, times, sizeof times) != sizeof times)
            file = -1;
    }
}
