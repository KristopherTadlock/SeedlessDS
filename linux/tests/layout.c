/* Prints where the two screens go: layout SHARED_PREFS GAME WIDTH HEIGHT [X Y]...
 *
 * The first two lines have the rectangles of the picture, then come its turn
 * and size, then for each screen the pixels of the window for the corners of
 * its two triangles, and for each point of the window where it touches the DS,
 * or "outside". */
#include <stdio.h>
#include <stdlib.h>

#include "seedless.h"
#include "ui.h"

void ui_open(void) { }
void ui_key(int code, int pressed) { (void)code; (void)pressed; }
void ui_stick(float x, float y) { (void)x; (void)y; }

int main(int argc, char **argv)
{
    static config_t config;
    screens_t s;
    float vertices[24];

    if (argc < 5 || argc % 2 == 0)
        return 2;
    const int width = atoi(argv[3]), height = atoi(argv[4]);
    config_load(&config, argv[1], argv[2]);
    layout_screens(&config.current, &config.top, &config.bottom, width, height, &s);
    printf("%f %f %f %f\n%f %f %f %f\n", s.top.x, s.top.y, s.top.w, s.top.h,
           s.bottom.x, s.bottom.y, s.bottom.w, s.bottom.h);
    printf("%d %f %f\n", s.turn, s.width, s.height);
    layout_vertices(&s, width, height, vertices);
    for (int i = 0; i < 24; i += 2)
        printf("%f %f%c", (vertices[i] + 1) / 2 * (float)width, (1 - vertices[i + 1]) / 2 * (float)height,
               i % 12 == 10 ? '\n' : ' ');
    for (int i = 5; i < argc; i += 2) {
        int x, y;
        if (layout_touch(&s, (float)atof(argv[i]), (float)atof(argv[i + 1]), &x, &y))
            printf("%d %d\n", x, y);
        else
            printf("outside\n");
    }
    return 0;
}
