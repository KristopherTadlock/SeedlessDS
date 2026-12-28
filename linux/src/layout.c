#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "seedless.h"

/* DsGlView's screen maths, with its float arithmetic, and how far the activity
 * turns. Where a screen was moved to is not as in the app: see ui/README.md.
 * The app shows one screen for a Dual Screen preset only while a second
 * display is attached, which never happens here: with a preset there are always
 * two screens, in the layout that the preset has set. */

#define DS_WIDTH 256.0f
#define DS_HEIGHT 192.0f

static void fit(const settings_t *settings, float room_width, float room_height, float *width, float *height)
{
    const float aspect = DS_WIDTH / DS_HEIGHT;
    if (room_width / room_height > aspect) {
        *width = room_height * aspect;
        *height = room_height;
    } else {
        *width = room_width;
        *height = room_width / aspect;
    }
    if (settings->integer_scale) {
        float factor = fmaxf(floorf(*width / DS_WIDTH), 1.0f);
        *width = DS_WIDTH * factor;
        *height = DS_HEIGHT * factor;
    }
}

static rect_t move(rect_t r, float width, float height, const nudge_t *nudge)
{
    float center_x = width / 2, center_y = height / 2;
    return (rect_t){
        .x = center_x + (r.x - center_x) * nudge->scale + nudge->x * width,
        .y = center_y + (r.y - center_y) * nudge->scale + nudge->y * height,
        .w = r.w * nudge->scale,
        .h = r.h * nudge->scale,
    };
}

/* --- turning --- */

/* EmulatorActivity.applyOrientation(), and where Android turns to for each of
 * its orientations. The window is upright as the player holds the device. A
 * square one is upright in both ways, so it only turns upside down. A monitor
 * is not turned by hand: Android shows the turned picture upright there. */
int layout_turn(const settings_t *settings, int width, int height)
{
    enum { ANY, LANDSCAPE, REVERSE_LANDSCAPE, PORTRAIT, REVERSE_PORTRAIT };
    static const char *const panels[] = { "DSI", "eDP", "LVDS", "DPI" };
    const char *output = getenv("THIMSY_OUTPUT");

    if (output != NULL && *output != 0) {
        int panel = 0;
        for (size_t i = 0; i < sizeof panels / sizeof *panels; i++)
            panel |= strncmp(output, panels[i], strlen(panels[i])) == 0;
        if (!panel)
            return 0;
    }
    switch (settings->layout == LAYOUT_VERTICAL ? PORTRAIT : settings->rotation_mode) {
    case LANDSCAPE: return width >= height ? 0 : 90;
    case REVERSE_LANDSCAPE: return width >= height ? 180 : 270;
    case PORTRAIT: return height >= width ? 0 : 270;
    case REVERSE_PORTRAIT: return height >= width ? 180 : 90;
    default: return 0;
    }
}

/* A point of the picture, which is `width` wide, to the window and back. */
void layout_to_window(const screens_t *screens, float *x, float *y)
{
    const float width = screens->width, height = screens->height, px = *x, py = *y;
    switch (screens->turn) {
    case 90: *x = height - py; *y = px; break;
    case 180: *x = width - px; *y = height - py; break;
    case 270: *x = py; *y = width - px; break;
    default: break;
    }
}

void layout_from_window(int turn, float width, float height, float *x, float *y)
{
    const float wx = *x, wy = *y;
    switch (turn) {
    case 90: *x = wy; *y = height - wx; break;
    case 180: *x = width - wx; *y = height - wy; break;
    case 270: *x = width - wy; *y = wx; break;
    default: break;
    }
}

/* --- the two screens --- */

void layout_screens(const settings_t *settings, const nudge_t *top, const nudge_t *bottom,
                    int width, int height, screens_t *screens)
{
    rect_t first, second;
    float sw, sh;

    if (settings->swap_screens) {
        const nudge_t *other = top;
        top = bottom;
        bottom = other;
    }
    memset(screens, 0, sizeof *screens);
    if (width <= 0 || height <= 0)
        return;
    screens->turn = layout_turn(settings, width, height);
    const int across = screens->turn % 180 != 0;
    const float w = (float)(across ? height : width), h = (float)(across ? width : height);
    screens->width = w;
    screens->height = h;

    if (settings->dual_screen_preset == 0 && settings->single_screen) {
        fit(settings, w, h, &sw, &sh);
        first = (rect_t){ (w - sw) / 2, (h - sh) / 2, sw, sh };
        if (settings->layout == LAYOUT_FULL)
            first = (rect_t){ 0, 0, w, h };
        if ((settings->single_bottom != 0) != (settings->swap_screens != 0))
            screens->bottom = move(first, w, h, bottom);
        else
            screens->top = move(first, w, h, top);
        return;
    }

    if (settings->layout == LAYOUT_LARGE) {
        fit(settings, w * 0.72f, h, &sw, &sh);
        first = (rect_t){ 0, (h - sh) / 2, sw, sh };
        sw = w * 0.24f;
        sh = sw / (DS_WIDTH / DS_HEIGHT);
        second = (rect_t){ w - sw - 8, h - sh - 8, sw, sh };
    } else if (settings->layout == LAYOUT_VERTICAL) {
        fit(settings, w, h / 2, &sw, &sh);
        first = (rect_t){ (w - sw) / 2, h / 2 - sh, sw, sh };
        second = (rect_t){ first.x, h / 2, sw, sh };
    } else if (settings->layout == LAYOUT_FULL) {
        first = (rect_t){ 0, 0, w / 2, h };
        second = (rect_t){ w / 2, 0, w / 2, h };
    } else { /* also "Integer scale", 3, which the app draws like this too */
        const float half = w / 2;
        fit(settings, half, h, &sw, &sh);
        first = (rect_t){ (half - sw) / 2, (h - sh) / 2, sw, sh };
        second = first;
        second.x += half;
    }
    screens->top = move(settings->swap_screens ? second : first, w, h, top);
    screens->bottom = move(settings->swap_screens ? first : second, w, h, bottom);
}

const char *layout_places(int layout)
{
    switch (layout) {
    case LAYOUT_LARGE: return "large_";
    case LAYOUT_VERTICAL: return "vertical_";
    case LAYOUT_FULL: return "full_";
    default: return "";
    }
}

void layout_show_touch(settings_t *settings)
{
    settings->single_bottom = !settings->swap_screens;
}

int layout_same(const settings_t *a, const settings_t *b)
{
    return a->integer_scale == b->integer_scale && a->dual_screen_preset == b->dual_screen_preset
        && a->single_screen == b->single_screen && a->single_bottom == b->single_bottom
        && a->swap_screens == b->swap_screens && a->layout == b->layout && a->rotation_mode == b->rotation_mode;
}

static void quad(const screens_t *screens, const rect_t *r, float width, float height, float out[12])
{
    /* the corners in the order of the core's texture coordinates */
    static const int corners[6][2] = { { 0, 0 }, { 0, 1 }, { 1, 1 }, { 0, 0 }, { 1, 1 }, { 1, 0 } };
    for (int i = 0; i < 6; i++) {
        float x = r->x + (corners[i][0] ? r->w : 0), y = r->y + (corners[i][1] ? r->h : 0);
        layout_to_window(screens, &x, &y);
        out[i * 2] = x / width * 2 - 1;
        out[i * 2 + 1] = 1 - y / height * 2;
    }
}

void layout_vertices(const screens_t *screens, int width, int height, float vertices[24])
{
    quad(screens, &screens->top, (float)width, (float)height, vertices);
    quad(screens, &screens->bottom, (float)width, (float)height, vertices + 12);
}

int layout_touch(const screens_t *screens, float x, float y, int *touch_x, int *touch_y)
{
    const rect_t *r = &screens->bottom;
    if (r->w <= 0 || r->h <= 0)
        return 0;
    layout_from_window(screens->turn, screens->width, screens->height, &x, &y);
    x = (x - r->x) / r->w;
    y = (y - r->y) / r->h;
    if (!(x >= 0 && x <= 1 && y >= 0 && y <= 1))
        return 0;
    *touch_x = (int)(x * 255);
    *touch_y = (int)(y * 191);
    return 1;
}

int layout_from_touch(const screens_t *screens, float touch_x, float touch_y, float *x, float *y)
{
    const rect_t *r = &screens->bottom;
    if (r->w <= 0 || r->h <= 0)
        return 0;
    /* the middle of the dot */
    *x = r->x + (touch_x + 0.5f) / DS_WIDTH * r->w;
    *y = r->y + (touch_y + 0.5f) / DS_HEIGHT * r->h;
    return 1;
}
