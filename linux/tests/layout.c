/* Prints where the two screens go: layout SHARED_PREFS GAME WIDTH HEIGHT */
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

    if (argc != 5)
        return 2;
    config_load(&config, argv[1], argv[2]);
    layout_screens(&config.current, &config.top, &config.bottom, atoi(argv[3]), atoi(argv[4]), &s);
    printf("%f %f %f %f\n%f %f %f %f\n", s.top.x, s.top.y, s.top.w, s.top.h,
           s.bottom.x, s.bottom.y, s.bottom.w, s.bottom.h);
    return 0;
}
