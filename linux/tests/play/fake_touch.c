/* A touch screen for the virtual display, which has none: SDL says that one is
 * there, and its events come from the pipe FAKE_TOUCH, a line for each:
 * "down FINGER X Y", "move FINGER X Y" or "up FINGER X Y", from 0 to 1. They
 * go through SDL's queue as those of a real one do: one with each
 * SDL_PollEvent(), and all that are there with SDL_PumpEvents(). For
 * LD_PRELOAD. */
#include <dlfcn.h>
#include <fcntl.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include <SDL.h>

int SDL_GetNumTouchDevices(void) { return 1; }

static int next_line(char *line, size_t size)
{
    static int file = -2;
    static char text[4096];
    static size_t length;

    if (file == -2) {
        const char *name = getenv("FAKE_TOUCH");
        file = name != NULL ? open(name, O_RDWR | O_NONBLOCK | O_CLOEXEC) : -1;
    }
    if (file < 0)
        return 0;
    if (length < sizeof text) {
        ssize_t got = read(file, text + length, sizeof text - length);
        if (got > 0)
            length += (size_t)got;
    }
    const char *end = memchr(text, '\n', length);
    if (end == NULL)
        return 0;
    size_t used = (size_t)(end - text) + 1;
    snprintf(line, size, "%.*s", (int)(used - 1), text);
    memmove(text, text + used, length - used);
    length -= used;
    return 1;
}

/* Returns 0 when no line is left. */
static int queue_line(void)
{
    char line[128], kind[8];
    int finger;
    float x, y;
    SDL_Event event;

    if (!next_line(line, sizeof line))
        return 0;
    if (sscanf(line, "%7s %d %f %f", kind, &finger, &x, &y) != 4)
        return 1;
    memset(&event, 0, sizeof event);
    event.type = strcmp(kind, "down") == 0 ? SDL_FINGERDOWN : strcmp(kind, "up") == 0 ? SDL_FINGERUP : SDL_FINGERMOTION;
    event.tfinger.touchId = 1;
    event.tfinger.fingerId = finger;
    event.tfinger.x = x;
    event.tfinger.y = y;
    event.tfinger.pressure = 1;
    if (SDL_PushEvent(&event) != 1)
        fprintf(stderr, "fake_touch: error: %s\n", SDL_GetError());
    return 1;
}

int SDL_PollEvent(SDL_Event *event)
{
    static int (*poll)(SDL_Event *);

    if (poll == NULL)
        poll = (int (*)(SDL_Event *))dlsym(RTLD_NEXT, "SDL_PollEvent");
    queue_line();
    return poll(event);
}

void SDL_PumpEvents(void)
{
    static void (*pump)(void);

    if (pump == NULL)
        pump = (void (*)(void))dlsym(RTLD_NEXT, "SDL_PumpEvents");
    while (queue_line())
        ;
    pump();
}
