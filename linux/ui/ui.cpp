// The stack of screens, their keys and touches, and Dear ImGui around them.
//
// Dear ImGui only draws here: its fonts, its lists of shapes and its renderer
// for OpenGL ES 2. It has no windows and gets no input, because the screens
// work with one cursor and a pad as the app's do. All of it, with the textures,
// is there only while something is visible.
#include "ui.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

#include <malloc.h>

#include <GLES2/gl2.h>

#include "app_api.h"
#include "backends/imgui_impl_opengl3.h"
#include "internal.h"
#include "layer.h"
#include "play.h"

static constexpr Uint32 REPEAT_AFTER_MS = 400, REPEAT_MS = 60, MESSAGE_MS = 2500;
static constexpr int IDLE_FRAMES = 120; // a pop-up is soon followed by the next
static constexpr float DRAG_DP = 8;
static constexpr Uint32 MOUSE_MS = 4000;
static constexpr SDL_FingerID MOUSE_FINGER = 0x6d6f757365; // an id that no touch screen has

namespace {
struct Ui {
    std::vector<ScreenPtr> stack;
    std::vector<ScreenPtr> gone;    // closed, but perhaps still running
    bool asked = false;             // the menu, before the game runs
    bool dirty = false;
    int running = 0;                // inside a function of a screen
    bool context = false, started = false;
    int idle = 0;
    Uint32 last_frame = 0;

    StickKeys stick;
    int repeat = 0;
    Uint32 repeat_at = 0;

    float width = 0, height = 0;    // of the turned picture
    float scale = 1;
    Pointer pointer = {};
    bool tap = false;
    // Until a picture is out after the finger went down, no screen sees it: a
    // frame that waits for Thimsy's Quick Menu shows that the touch was for that.
    bool new_touch = false, new_tap = false;
    SDL_FingerID finger = 0;
    struct {
        bool placed, shown, down;
        float x, y;
        Uint32 until;
    } mouse = {};

    std::string message;
    Uint32 message_until = 0;
};
}
static Ui ui;

static bool passed(Uint32 time) { return static_cast<Sint32>(SDL_GetTicks() - time) >= 0; }
static int until(Uint32 time) { return std::max(static_cast<int>(static_cast<Sint32>(time - SDL_GetTicks())), 0); }

// --- the stack ---

namespace {
// A screen may close itself: it is deleted when none of its functions runs.
struct Running {
    Running() { ui.running++; }
    ~Running()
    {
        if (--ui.running == 0) {
            std::vector<ScreenPtr> gone = std::move(ui.gone);
            ui.gone.clear();
        }
    }
};
}

static void changed()
{
    ui.dirty = true;
    ui.repeat = 0;
    ui.tap = ui.new_tap = false;
}

void ui_push(ScreenPtr screen)
{
    if (screen == nullptr)
        return;
    Running running;
    bool first = ui.stack.empty();
    ui.stack.push_back(std::move(screen));
    changed();
    if (first) {
        ui.stick.reset();
        ui.pointer = {};
        ui.mouse = {};
        app_screens_opened();
    }
}

void ui_pop(Screen *screen)
{
    Running running;
    auto found = std::find_if(ui.stack.begin(), ui.stack.end(), [&](const ScreenPtr &s) { return s.get() == screen; });
    if (found == ui.stack.end())
        return;
    for (auto at = found; at != ui.stack.end(); ++at)
        ui.gone.push_back(std::move(*at));
    ui.stack.erase(found, ui.stack.end());
    changed();
    if (ui.stack.empty()) {
        ui.message.clear();
        app_screens_closed();
    }
}

void ui_close_all()
{
    if (!ui.stack.empty())
        ui_pop(ui.stack.front().get());
}

void ui_redraw() { ui.dirty = true; }

void ui_message(const std::string &text)
{
    ui.message = text;
    ui.message_until = SDL_GetTicks() + MESSAGE_MS;
    ui.dirty = true;
}

extern "C" void ui_open(void)
{
    if (!app_playing())
        ui.asked = true;
    else if (ui.stack.empty())
        ui_push(make_game_menu());
}

extern "C" void ui_close(void) { ui_close_all(); }
extern "C" int ui_is_open(void) { return !ui.stack.empty(); }

// --- input ---

static void send_key(int code, bool down)
{
    Running running;
    if (ui.stack.empty())
        return;
    ui.dirty = true;
    ui.stack.back()->key(code, down);
}

extern "C" void ui_key(int code, int pressed)
{
    if (ui.stack.empty())
        return;
    if (!pressed) {
        if (ui.repeat == code)
            ui.repeat = 0;
        send_key(code, false);
        return;
    }
    bool raw = ui.stack.back()->captures();
    ui.repeat = 0;
    send_key(code, true);
    if (!raw && !ui.stack.empty() && code >= KEY_UP && code <= KEY_RIGHT) {
        ui.repeat = code;
        ui.repeat_at = SDL_GetTicks() + REPEAT_AFTER_MS;
    }
}

extern "C" void ui_stick(float x, float y)
{
    int before = ui.stick.held();
    int key = ui.stick.move(x, y);
    if (before != 0 && ui.stick.held() != before)
        ui_key(before, 0);
    if (key != 0)
        ui_key(key, 1);
}

static void repeat_key()
{
    if (ui.repeat == 0 || !passed(ui.repeat_at))
        return;
    int code = ui.repeat;
    ui.repeat_at = SDL_GetTicks() + REPEAT_MS;
    send_key(code, true);
}

// A touch of the window where the turned picture has it.
static void turned(const SDL_TouchFingerEvent &event, float &x, float &y)
{
    int width, height;
    app_window_size(&width, &height);
    float w = static_cast<float>(width), h = static_cast<float>(height);
    float at_x = event.x * w, at_y = event.y * h;
    switch (play_turn()) {
    case 90: x = at_y; y = w - at_x; break;
    case 180: x = w - at_x; y = h - at_y; break;
    case 270: x = h - at_y; y = at_x; break;
    default: x = at_x; y = at_y; break;
    }
}

// The place is one of the turned picture.
static void touch(Uint32 type, SDL_FingerID finger, float x, float y)
{
    Pointer &p = ui.pointer;
    if (type == SDL_FINGERDOWN) {
        if (p.down)
            return;
        ui.finger = finger;
        p.x = p.start_x = x;
        p.y = p.start_y = y;
        p.down = true;
        p.dragging = false;
        ui.tap = ui.new_tap = false;
        ui.new_touch = true;
    } else if (!p.down || finger != ui.finger) {
        return;
    } else {
        p.x = x;
        p.y = y;
        if (std::hypot(p.x - p.start_x, p.y - p.start_y) > dp(DRAG_DP))
            p.dragging = true;
        if (type == SDL_FINGERUP) {
            p.down = false;
            (ui.new_touch ? ui.new_tap : ui.tap) = !p.dragging;
        }
    }
    ui.dirty = true;
}

// Only how far it moves counts, as over the game, and to the right is to the
// right of the picture as it is seen. SDL tells first where the mouse rests.
static void mouse(const SDL_Event &event)
{
    const bool moves = event.type == SDL_MOUSEMOTION;
    if ((moves ? event.motion.which : event.button.which) == SDL_TOUCH_MOUSEID
        || (moves ? event.motion.xrel == 0 && event.motion.yrel == 0 : event.button.button != SDL_BUTTON_LEFT))
        return;
    int width, height;
    app_window_size(&width, &height);
    if (play_turn() % 180 != 0)
        std::swap(width, height);
    const float right = static_cast<float>(std::max(width - 1, 0)), low = static_cast<float>(std::max(height - 1, 0));
    auto &m = ui.mouse;
    if (!m.placed) {
        m.placed = true;
        m.x = right / 2;
        m.y = low / 2;
    }
    if (moves) {
        m.x = std::clamp(m.x + static_cast<float>(event.motion.xrel), 0.0f, right);
        m.y = std::clamp(m.y + static_cast<float>(event.motion.yrel), 0.0f, low);
    } else {
        m.down = event.button.state == SDL_PRESSED;
    }
    m.shown = true;
    m.until = SDL_GetTicks() + MOUSE_MS;
    ui.dirty = true;
    if (!moves || m.down)
        touch(moves ? SDL_FINGERMOTION : m.down ? SDL_FINGERDOWN : SDL_FINGERUP, MOUSE_FINGER, m.x, m.y);
}

extern "C" int ui_mouse_place(float *x, float *y, int *pressed)
{
    *x = ui.mouse.x;
    *y = ui.mouse.y;
    *pressed = ui.mouse.down;
    return ui.mouse.shown;
}

extern "C" void ui_forget_touch(void)
{
    ui.pointer = {};
    ui.tap = ui.new_touch = ui.new_tap = false;
    ui.dirty = true;
}

extern "C" int ui_event(const SDL_Event *event)
{
    if (ui.stack.empty())
        return 0;
    switch (event->type) {
    case SDL_FINGERDOWN:
    case SDL_FINGERMOTION:
    case SDL_FINGERUP: {
        float x, y;
        turned(event->tfinger, x, y);
        touch(event->type, event->tfinger.fingerId, x, y);
        return 1;
    }
    case SDL_MOUSEMOTION:
    case SDL_MOUSEBUTTONDOWN:
    case SDL_MOUSEBUTTONUP:
        mouse(*event);
        return 1;
    case SDL_TEXTINPUT:
    case SDL_TEXTEDITING:
        if (text_entry_event(ui.stack.back().get(), event))
            ui.dirty = true;
        return 1;
    default:
        return 0;
    }
}

Pointer &ui_pointer() { return ui.pointer; }
const Pointer &pointer() { return ui.pointer; }
bool &ui_tap() { return ui.tap; }

extern "C" int ui_next_ms(void)
{
    int next = -1;
    auto sooner = [&](int ms) {
        if (ms >= 0 && (next < 0 || ms < next))
            next = ms;
    };
    repeat_key();
    if (ui.mouse.shown && !ui.mouse.down) {
        if (passed(ui.mouse.until)) {
            ui.mouse.shown = false;
            ui.dirty = true;
        } else {
            sooner(until(ui.mouse.until));
        }
    }
    if (!ui.stack.empty()) {
        Running running;
        sooner(ui.stack.back()->next_ms());
    }
    if (ui.stack.empty() || ui.dirty)
        return 0;
    if (ui.repeat != 0)
        sooner(until(ui.repeat_at));
    if (!ui.message.empty())
        sooner(until(ui.message_until));
    if (ra_layer.visible())
        sooner(ra_layer.next_ms());
    // a pop-up that has just gone has to disappear from the display too
    static bool was_visible;
    bool visible = ra_layer.visible() != 0;
    if (visible != was_visible)
        next = 0;
    was_visible = visible;
    return next;
}

// --- Dear ImGui ---

float dp(float size) { return size * ui.scale; }

void ui_set_scale(float width, float height)
{
    // The app's screens are made for phones, 360 dp wide and more. A display
    // of a handheld is about as large, so its shorter side is 360 dp.
    ui.scale = std::max(std::min(width, height) / 360.0f, 1.0f);
}

ImDrawList *ui_list() { return ImGui::GetBackgroundDrawList(); }

static void stop_context()
{
    if (!ui.context)
        return;
    if (ui.started && !ui_hooks.no_renderer)
        ImGui_ImplOpenGL3_Shutdown();
    ImGui::DestroyContext();
    fonts_stop();
    ui.context = ui.started = false;
    malloc_trim(0); // back to the system: the game may need it
}

static bool start_context()
{
    if (ui.context)
        return true;
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ui.context = true;
    ImGuiIO &io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.LogFilename = nullptr;
    ui.started = ui_hooks.no_renderer || ImGui_ImplOpenGL3_Init("#version 100");
    if (ui_hooks.no_renderer)
        io.BackendFlags |= ImGuiBackendFlags_RendererHasTextures;
    if (!ui.started || !fonts_start()) {
        fprintf(stderr, "seedlessds: cannot draw the menu\n");
        stop_context();
        return false;
    }
    ui.last_frame = SDL_GetTicks();
    return true;
}

// Turns what was drawn clockwise into the window.
static void turn_shapes(ImDrawData *data, int turn, float width, float height)
{
    auto place = [&](ImVec2 p) {
        switch (turn) {
        case 90: return ImVec2(width - p.y, p.x);
        case 180: return ImVec2(width - p.x, height - p.y);
        case 270: return ImVec2(p.y, height - p.x);
        default: return p;
        }
    };
    for (ImDrawList *list : data->CmdLists) {
        for (ImDrawVert &vertex : list->VtxBuffer)
            vertex.pos = place(vertex.pos);
        for (ImDrawCmd &command : list->CmdBuffer) {
            ImVec4 &clip = command.ClipRect;
            ImVec2 a = place(ImVec2(clip.x, clip.y)), b = place(ImVec2(clip.z, clip.w));
            clip = ImVec4(std::min(a.x, b.x), std::min(a.y, b.y), std::max(a.x, b.x), std::max(a.y, b.y));
        }
    }
    data->DisplaySize = ImVec2(width, height);
}

static void render(int turn, float width, float height)
{
    ImGui::Render();
    ImDrawData *data = ImGui::GetDrawData();
    if (turn != 0)
        turn_shapes(data, turn, width, height);
    if (!ui_hooks.no_renderer) {
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        ImGui_ImplOpenGL3_RenderDrawData(data);
        return;
    }
    for (ImTextureData *texture : ImGui::GetPlatformIO().Textures) {
        if (texture->Status == ImTextureStatus_WantDestroy) {
            texture->SetTexID(ImTextureID_Invalid);
            texture->SetStatus(ImTextureStatus_Destroyed);
        } else if (texture->Status != ImTextureStatus_OK) {
            texture->SetTexID(1);
            texture->SetStatus(ImTextureStatus_OK);
        }
    }
}

static void draw_message()
{
    if (ui.message.empty())
        return;
    if (passed(ui.message_until)) {
        ui.message.clear();
        return;
    }
    float room = std::min(ui.width - dp(48), dp(420));
    float w = std::min(text_width(ui.message, 12.5f), room);
    float h = draw_paragraph(0, 0, room, ui.message, 12.5f, 0);
    float x = (ui.width - w) / 2, y = ui.height - dp(48) - h;
    fill(x - dp(14), y - dp(9), w + dp(28), h + dp(18), color::SURFACE3, 12);
    draw_paragraph(x, y, room, ui.message, 12.5f, color::TEXT);
}

static void draw_screens()
{
    size_t first = ui.stack.size();
    while (first > 0 && ui.stack[first - 1]->is_dialog())
        first--;
    first = first > 0 ? first - 1 : 0;
    // a screen below the upper one is not to use the tap
    bool tap = ui.tap;
    const Pointer real = ui.pointer, pointer = ui.new_touch ? Pointer{} : real;
    for (size_t i = first; i < ui.stack.size(); i++) {
        bool upper = i + 1 == ui.stack.size();
        ui.tap = upper && tap;
        if (!upper)
            ui.pointer = {};
        else
            ui.pointer = pointer;
        if (ui.stack[i]->is_dialog())
            fill(0, 0, ui.width, ui.height, color::SCRIM);
        ui.stack[i]->draw(ui.width, ui.height);
        if (upper)
            tap = ui.tap; // it may be used up, and another screen be open now
    }
    ui.pointer = real;
    ui.tap = false;
    if (ui.new_touch) { // the next frame has it
        ui.tap = ui.new_tap;
        ui.new_touch = ui.new_tap = false;
        ui.dirty = true;
    }
}

extern "C" void ui_frame(int width, int height)
{
    if (ui.asked && app_playing()) {
        ui.asked = false;
        ui_open();
    }
    bool open = !ui.stack.empty();
    bool play = play_layer.visible() && (!open || ui.stack.back()->see_through());
    bool ra = ra_layer.visible();
    bool pen = pen_layer.visible();
    if (!open && !play && !ra && !pen) {
        // the menu is over: at once; after a pop-up a little later
        if (ui.context && (ui.idle == 0 || --ui.idle == 0))
            stop_context();
        return;
    }
    ui.idle = open ? 0 : IDLE_FRAMES;
    if (!start_context()) {
        ui_close_all();
        return;
    }

    const int turn = play_turn();
    const float w = static_cast<float>(width), h = static_cast<float>(height);
    ui.width = turn % 180 == 0 ? w : h;
    ui.height = turn % 180 == 0 ? h : w;
    ui_set_scale(ui.width, ui.height);

    if (!ui_hooks.no_renderer)
        ImGui_ImplOpenGL3_NewFrame();
    ImGuiIO &io = ImGui::GetIO();
    Uint32 now = SDL_GetTicks();
    io.DisplaySize = ImVec2(ui.width, ui.height);
    io.DeltaTime = std::clamp(static_cast<float>(now - ui.last_frame) / 1000.0f, 0.001f, 0.1f);
    ui.last_frame = now;
    ImGui::NewFrame();
    ui.dirty = false;
    // Closed screens stay until the picture is out: it may show their textures.
    Running running;
    if (play)
        play_layer.draw(static_cast<int>(ui.width), static_cast<int>(ui.height));
    if (open)
        draw_screens();
    draw_message();
    if (ra)
        ra_layer.draw(static_cast<int>(ui.width), static_cast<int>(ui.height));
    if (pen)
        pen_layer.draw(static_cast<int>(ui.width), static_cast<int>(ui.height));
    render(turn, w, h);
}

extern "C" void ui_stop(void)
{
    ui.stack.clear();
    ui.gone.clear();
    ui.asked = false;
    stop_context();
}

// --- textures ---

ImTextureID texture_rgba(int width, int height, const void *pixels, bool smooth)
{
    if (ui_hooks.no_renderer)
        return 2;
    GLuint texture = 0;
    GLint before = 0;
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &before);
    glGenTextures(1, &texture);
    glBindTexture(GL_TEXTURE_2D, texture);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, smooth ? GL_LINEAR : GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, smooth ? GL_LINEAR : GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(before));
    return texture;
}

void texture_free(ImTextureID texture)
{
    GLuint name = static_cast<GLuint>(texture);
    if (texture != ImTextureID_Invalid && !ui_hooks.no_renderer)
        glDeleteTextures(1, &name);
}
