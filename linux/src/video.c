#include <stdio.h>
#include <string.h>

#include <GLES2/gl2.h>

#include "seedless.h"

/* DsGlView: the core uploads its two screens into two textures and draws them
 * through the user's filter, straight into the window. */

/* the core's (hires_runtime.h, present_hook.h) */
unsigned recon_page_scale(void);
void recon_present_set_mode(unsigned mode);

/* Places in the vertex buffer. The filters use the quads of the whole window
 * for passes before the last. */
#define VERTEX_BYTES 4416
#define SCREEN_QUADS 0
#define WINDOW_QUAD_1 96
#define WINDOW_QUAD_2 144
#define TEXTURE_QUADS 2208
#define FLOAT_BYTES 4

#define TOP_VERTEX 0
#define BOTTOM_VERTEX 6
#define WINDOW_VERTEX 18
_Static_assert(WINDOW_QUAD_2 == WINDOW_VERTEX * 2 * FLOAT_BYTES, "the vertex number fits the place");

int video_open(video_t *video)
{
    memset(video, 0, sizeof *video);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_ES);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 2);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 0);
    SDL_GL_SetAttribute(SDL_GL_RED_SIZE, 8);
    SDL_GL_SetAttribute(SDL_GL_GREEN_SIZE, 8);
    SDL_GL_SetAttribute(SDL_GL_BLUE_SIZE, 8);
    SDL_GL_SetAttribute(SDL_GL_ALPHA_SIZE, 0);
    SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 0);
    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
    video->window = SDL_CreateWindow("SeedlessDS", SDL_WINDOWPOS_UNDEFINED, SDL_WINDOWPOS_UNDEFINED, 640, 480,
                                     SDL_WINDOW_OPENGL | SDL_WINDOW_FULLSCREEN_DESKTOP | SDL_WINDOW_ALLOW_HIGHDPI);
    if (video->window != NULL)
        video->context = SDL_GL_CreateContext(video->window);
    if (video->context == NULL) {
        fprintf(stderr, "seedlessds: cannot open the screen: %s\n", SDL_GetError());
        video_close(video);
        return -1;
    }
    if (SDL_GL_SetSwapInterval(1) != 0)
        fprintf(stderr, "seedlessds: no vertical sync: %s\n", SDL_GetError());
    SDL_ShowCursor(SDL_DISABLE);
    SDL_GL_GetDrawableSize(video->window, &video->width, &video->height);
    fprintf(stderr, "seedlessds: %dx%d with %s\n", video->width, video->height,
            (const char *)glGetString(GL_RENDERER));
    return 0;
}

void video_close(video_t *video)
{
    if (video->context != NULL)
        SDL_GL_DeleteContext(video->context);
    if (video->window != NULL)
        SDL_DestroyWindow(video->window);
    memset(video, 0, sizeof *video);
}

static void make_textures(const video_t *video)
{
    int width = (int)(256 * video->scale), height = (int)(192 * video->scale);
    for (int i = 0; i < 2; i++) {
        glBindTexture(GL_TEXTURE_2D, video->textures[i]);
        if (video->textures_16bit)
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB, width, height, 0, GL_RGB, GL_UNSIGNED_SHORT_5_6_5, NULL);
        else
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    }
}

void video_start(video_t *video, nds_t *core, const settings_t *settings)
{
    static const float window_quad[12] = { -1, 1, -1, -1, 1, -1, -1, 1, 1, -1, 1, 1 };
#define UPRIGHT 0, 0, 0, 1, 1, 1, 0, 0, 1, 1, 1, 0
#define FLIPPED 0, 1, 0, 0, 1, 0, 0, 1, 1, 0, 1, 1
    static const float texture_quads[72] = { UPRIGHT, UPRIGHT, UPRIGHT, FLIPPED, UPRIGHT, UPRIGHT };
#undef UPRIGHT
#undef FLIPPED

    recon_present_set_mode(3); /* signal each frame and count them */
    video->scale = settings->hires_3d ? settings_scale(settings) : 1;
    glActiveTexture(GL_TEXTURE0);
    glGenTextures(2, video->textures);
    video->textures_16bit = settings->textures_16bit;
    video->hires_3d = settings->hires_3d;
    make_textures(video);
    nds_clear_screens(core, video->textures[0], video->textures[1]);

    glGenBuffers(1, &video->buffer);
    glBindBuffer(GL_ARRAY_BUFFER, video->buffer);
    glBufferData(GL_ARRAY_BUFFER, VERTEX_BYTES, NULL, GL_DYNAMIC_DRAW);
    glBufferSubData(GL_ARRAY_BUFFER, WINDOW_QUAD_1, sizeof window_quad, window_quad);
    glBufferSubData(GL_ARRAY_BUFFER, WINDOW_QUAD_2, sizeof window_quad, window_quad);
    glBufferSubData(GL_ARRAY_BUFFER, TEXTURE_QUADS, sizeof texture_quads, texture_quads);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_BLEND);
}

int video_resized(video_t *video)
{
    int width, height;
    SDL_GL_GetDrawableSize(video->window, &width, &height);
    if (width <= 0 || height <= 0 || (width == video->width && height == video->height))
        return 0;
    video->width = width;
    video->height = height;
    return 1;
}

static void setup_filter(const video_t *video, nds_t *core)
{
    nds_fx_setup(core, (int)(256 * video->scale), (int)(192 * video->scale), 0, 0, video->width, video->height);
}

void video_move(video_t *video, const config_t *config)
{
    float vertices[24];

    if (config->show_touch) {
        settings_t settings = config->current;
        layout_show_touch(&settings);
        layout_screens(&settings, &config->top, &config->bottom, video->width, video->height, &video->screens);
    } else {
        layout_screens(&config->current, &config->top, &config->bottom, video->width, video->height, &video->screens);
    }
    layout_vertices(&video->screens, video->width, video->height, vertices);
    glBindBuffer(GL_ARRAY_BUFFER, video->buffer);
    glBufferSubData(GL_ARRAY_BUFFER, SCREEN_QUADS, sizeof vertices, vertices);
}

void video_layout(video_t *video, nds_t *core, const config_t *config)
{
    char filter[sizeof config->current.filter + 32];

    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(0, 0, video->width, video->height);
    glClearColor(0, 0, 0, 1);
    video_move(video, config);

    snprintf(filter, sizeof filter, "SeedlessDS/shaders/%s.dfx", config->current.filter);
    if (nds_fx_load(core, filter, SCREEN_QUADS, TEXTURE_QUADS) != 0)
        fprintf(stderr, "seedlessds: cannot use the filter %s\n", config->current.filter);
    setup_filter(video, core);
}

void video_draw_black(void)
{
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glClear(GL_COLOR_BUFFER_BIT);
}

void video_draw(video_t *video, nds_t *core)
{
    const rect_t *top = &video->screens.top, *bottom = &video->screens.bottom;
    unsigned scale = video->hires_3d ? recon_page_scale() : video->scale;

    video_draw_black();
    glDisable(GL_BLEND);
    if (scale != video->scale && scale >= 1 && scale <= 8) {
        video->scale = scale;
        make_textures(video);
        setup_filter(video, core);
    }
    /* A screen that is not shown has an empty quad and the size of the other. */
    if (top->w <= 0)
        top = bottom;
    if (bottom->w <= 0)
        bottom = top;
    const nds_fx_frame_t frame = {
        .texture_top = video->textures[0],
        .texture_bottom = video->textures[1],
        .vertex_top = TOP_VERTEX,
        .vertex_bottom = BOTTOM_VERTEX,
        .vertex_intermediate = WINDOW_VERTEX,
        .top_width = (uint32_t)top->w,
        .top_height = (uint32_t)top->h,
        .bottom_width = (uint32_t)bottom->w,
        .bottom_height = (uint32_t)bottom->h,
    };
    nds_fx_render(core, &frame);
}

void video_format(video_t *video, nds_t *core, const settings_t *settings)
{
    video->scale = settings->hires_3d ? settings_scale(settings) : 1;
    video->textures_16bit = settings->textures_16bit;
    video->hires_3d = settings->hires_3d;
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glActiveTexture(GL_TEXTURE0);
    make_textures(video);
    /* the core's last picture has the old format */
    nds_clear_screens(core, video->textures[0], video->textures[1]);
    setup_filter(video, core);
}
