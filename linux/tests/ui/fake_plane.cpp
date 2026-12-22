// What libthimsy-plane has in the process (thimsy/plane.h).
#include <cstring>

#include "harness.h"

FakePlane fake_plane;

#define EXPORT __attribute__((visibility("default"), used))

extern "C" {
EXPORT int thimsy_plane_ready(void);
EXPORT int thimsy_plane_osk_open(int type);
EXPORT int thimsy_plane_osk_open_text(int type, const char *text);
EXPORT int thimsy_plane_osk_poll(char *text, unsigned long room);
EXPORT void thimsy_plane_osk_close(void);

int thimsy_plane_ready(void) { return fake_plane.ready; }

int thimsy_plane_osk_open_text(int type, const char *text)
{
    if (fake_plane.refuses)
        return 0;
    fake_plane.type = type;
    fake_plane.start = text;
    fake_plane.state = 0;
    return 1;
}

int thimsy_plane_osk_open(int type) { return thimsy_plane_osk_open_text(type, ""); }

int thimsy_plane_osk_poll(char *text, unsigned long room)
{
    if (fake_plane.state == 1)
        snprintf(text, room, "%s", fake_plane.text.c_str());
    return fake_plane.state;
}

void thimsy_plane_osk_close(void)
{
    fake_plane.closed++;
    fake_plane.state = -1;
}
}
