#include "harness.h"

#include <algorithm>
#include <cstring>
#include <fstream>

#include <unistd.h>

#include "imgui.h"

#define WEAK __attribute__((weak))

Fake fake;
std::vector<Drawn> drawn;

static void note(const std::string &call) { fake.calls.push_back(call); }

// --- app_api.h ---

extern "C" {
nds_t *app_core(void) { return nullptr; }
const char *app_rom(void) { return fake.rom.c_str(); }
const char *app_game(void) { return fake.game.c_str(); }
int app_playing(void) { return fake.playing; }
const settings_t *app_settings(void) { return &fake.settings; }
const settings_t *app_global_settings(void) { return &fake.global; }
int app_has_per_game(void) { return fake.per_game; }

int app_save_settings(int per_game, const settings_t *settings)
{
    note("save " + std::to_string(per_game));
    const settings_t changed = *settings;
    if (per_game) {
        fake.per_game = true;
        fake.settings = changed;
    } else {
        fake.global = changed;
        if (!fake.per_game)
            fake.settings = changed;
    }
    return fake.save_result;
}

int app_clear_per_game(void)
{
    note("clear");
    fake.per_game = false;
    fake.settings = fake.global;
    return fake.save_result;
}

int app_persist_display(app_change_fn change, void *argument)
{
    settings_t settings = fake.settings;
    change(&settings, argument);
    return app_save_settings(fake.per_game, &settings);
}

int app_needs_restart(void) { return 0; }
unsigned app_core_scale(void) { return settings_scale(&fake.settings); }
void app_keymap_changed(void) { note("keymap"); }
WEAK void app_layout_changed(void) { note("layout"); }
WEAK void app_preview_layout(const nudge_t *, const nudge_t *) { note("preview"); }
WEAK int app_state_save(int slot) { note("state save " + std::to_string(slot)); return 1; }
WEAK int app_state_load(int slot) { note("state load " + std::to_string(slot)); return 1; }
WEAK int app_state_delete(int slot) { note("state delete " + std::to_string(slot)); return 1; }
WEAK int app_state_exists(int) { return 0; }
WEAK int app_state_path(int, char *, size_t) { return -1; }
WEAK int app_user_file(const char *, char *, size_t) { return -1; }
WEAK const char *app_home(void) { return "."; }
WEAK const char *app_prefs_folder(void) { return "."; }
void app_reset(void) { note("reset"); }
void app_exit(void) { note("exit"); }
int app_lid_closed(void) { return fake.lid; }
void app_set_lid(int closed) { fake.lid = closed != 0; note("lid " + std::to_string(closed)); }
void app_pause(int reason, int on) { note("pause " + std::to_string(reason) + " " + std::to_string(on)); }
void app_screens_opened(void) { note("opened"); }
void app_screens_closed(void) { note("closed"); }

void app_shortcut(int function, int pressed)
{
    note("shortcut " + std::to_string(function) + " " + std::to_string(pressed));
}

int app_fast_forward(void) { return 0; }
int app_pen(void) { return fake.pen; }
void app_set_pen(int on) { fake.pen = on != 0; note("pen " + std::to_string(on)); }
WEAK int app_pen_place(float *, float *, int *) { return 0; }
int app_has_touch(void) { return fake.touch; }

// Where the settings put them; the test of the editor has its own.
WEAK const screens_t *app_screens(void)
{
    static const nudge_t place = { 1, 0, 0 };
    static screens_t screens;
    layout_screens(&fake.settings, &place, &place, fake.width, fake.height, &screens);
    return &screens;
}

void app_window_size(int *width, int *height)
{
    *width = fake.width;
    *height = fake.height;
}

void app_redraw(void) { }

// --- the core ---

WEAK int nds_rom_icon(const char *, uint32_t *palette, uint8_t *pixels, uint8_t *title)
{
    note("icon");
    if (!fake.icon)
        return 0;
    for (uint32_t i = 0; i < 16; i++)
        palette[i] = i == 0 ? 0 : 0xff000000 | i * 0x101010;
    for (int i = 0; i < 32 * 32; i++)
        pixels[i] = static_cast<uint8_t>(i % 16);
    memset(title, 0, 256);
    return 1;
}

// --- play.h ---

WEAK void play_start(void) { }
WEAK void play_stop(void) { }
WEAK void play_changed(void) { }
WEAK int play_controls_shown(void) { return fake.controls; }
WEAK void play_toggle_controls(void) { fake.controls = !fake.controls; note("controls"); }
WEAK uint32_t play_touch_keys(void) { return 0; }
WEAK void play_release(void) { }
WEAK int play_turn(void) { return fake.turn; }

// --- ra.h ---

WEAK void ra_start(const char *) { }
WEAK void ra_stop(void) { }
WEAK void ra_frame(void) { }
WEAK void ra_before_state_load(void) { }
WEAK void ra_after_state_load(int) { }
WEAK void ra_after_state_save(int) { }
WEAK void ra_state_deleted(int) { }
WEAK void ra_after_reset(void) { }
WEAK const char *ra_game_title(void) { return fake.title; }
WEAK int ra_has_leaderboards(void) { return fake.leaderboards; }

WEAK int ra_counts(int *earned, int *total)
{
    *earned = fake.earned;
    *total = fake.total;
    return fake.total > 0;
}

// --- layer.h ---

static int layer_waits(void) { return -1; }
static int controls_visible(void) { return fake.controls_layer; }
static int pop_up_visible(void) { return fake.pop_up; }
static int pen_visible(void) { return fake.pen_layer; }
static void draw_pen(int width, int) { draw_text(static_cast<float>(width) / 2, 4, "pointer", 12, color::TEXT); }
static void draw_controls(int, int height) { draw_text(4, static_cast<float>(height) / 2, "touch controls", 12, color::TEXT); }
static void draw_pop_up(int, int) { draw_text(4, 4, "pop-up", 12, color::TEXT); }

extern const layer_t play_layer WEAK;
extern const layer_t ra_layer WEAK;
extern const layer_t pen_layer WEAK;
const layer_t play_layer = { controls_visible, draw_controls, nullptr, layer_waits };
const layer_t pen_layer = { pen_visible, draw_pen, nullptr, layer_waits };
const layer_t ra_layer = { pop_up_visible, draw_pop_up, nullptr, layer_waits };
}

// --- parts.h ---

// Only a title and a way back.
class EmptyScreen : public Screen {
public:
    explicit EmptyScreen(string_id_t title) : title_(title) { }
    void draw(float width, float height) override
    {
        scaffold(width, height, tr(title_), "", { default_hints().back() }, [this] { ui_pop(this); });
    }
    void key(int code, bool down) override
    {
        if (down && key_is_cancel(code))
            ui_pop(this);
    }

private:
    string_id_t title_;
};

static ScreenPtr noted(const std::string &name, string_id_t title)
{
    note(name);
    return std::make_unique<EmptyScreen>(title);
}

WEAK ScreenPtr make_settings_screen(bool per_game)
{
    return noted(per_game ? "game settings" : "settings", per_game ? STR_common_game_settings : STR_common_settings);
}
WEAK ScreenPtr make_state_screen(bool load)
{
    return noted(load ? "load" : "states", load ? STR_common_load_state : STR_common_save_state);
}
WEAK ScreenPtr make_cheats_screen() { return noted("cheats", STR_common_cheats); }
WEAK ScreenPtr make_help_screen() { return noted("help", STR_common_help); }
WEAK ScreenPtr make_presets_screen() { return noted("presets", STR_common_dual_screen_presets); }
WEAK ScreenPtr make_edit_controls_screen() { return noted("edit controls", STR_menu_edit_controls); }
WEAK ScreenPtr make_achievements_screen() { return noted("achievements", STR_common_achievements); }
WEAK ScreenPtr make_leaderboards_screen() { return noted("leaderboards", STR_common_leaderboards); }
WEAK void ra_settings_rows(RowList &, std::function<void()>) { }

// --- the harness ---

static float screen_width() { return static_cast<float>(fake.turn % 180 ? fake.height : fake.width); }
static float screen_height() { return static_cast<float>(fake.turn % 180 ? fake.width : fake.height); }

static void note_text(const std::string &text, float x, float y, float w, float h, bool cut)
{
    const ImVec2 low = ui_list()->GetClipRectMin(), high = ui_list()->GetClipRectMax();
    const float middle = y + h / 2;
    if (middle < low.y || middle >= high.y || middle < 0 || middle >= screen_height())
        return;
    if (x < 0 || x + w > screen_width() + 1) {
        check_failures++;
        std::cerr << "FAILED: \"" << text << "\" is from " << x << " to " << x + w << " in a window of "
                  << screen_width() << "\n";
    }
    drawn.push_back({ text, x, y, w, h, cut });
}

void test_start(int width, int height)
{
    static const char *const cjk[] = { "/usr/share/fonts/opentype/noto/NotoSansCJK-Regular.ttc",
                                       "/usr/share/fonts/thimsy/NotoSansCJK-Regular.ttc" };
    ui_stop();
    fake = Fake();
    settings_defaults(&fake.global);
    fake.settings = fake.global;
    fake.width = width;
    fake.height = height;
    fake.rom = "Smoke (Test).nds";
    std::ofstream(fake.rom, std::ios::binary) << std::string(0x68, ' ') << "icon" << std::string(1000, ' ');
    drawn.clear();
    ui_hooks.no_renderer = true;
    ui_hooks.text = note_text;
    ui_hooks.fonts = TEST_FONTS;
    ui_hooks.cjk_font = access(cjk[0], R_OK) == 0 ? cjk[0] : cjk[1];
}

void test_stop() { ui_stop(); }

void frame()
{
    drawn.clear();
    ui_frame(fake.width, fake.height);
}

void press(int code)
{
    ui_key(code, 1);
    ui_key(code, 0);
    frame();
}

void press_times(int code, int times)
{
    while (times-- > 0)
        press(code);
}

void run_for(int ms)
{
    const Uint32 end = SDL_GetTicks() + static_cast<Uint32>(ms);
    while (static_cast<Sint32>(end - SDL_GetTicks()) > 0 && ui_is_open()) {
        if (ui_next_ms() == 0)
            frame();
        else
            SDL_Delay(4);
    }
}

const Drawn *find_text(const std::string &text)
{
    auto found = std::find_if(drawn.rbegin(), drawn.rend(), [&](const Drawn &d) { return d.text == text; });
    return found == drawn.rend() ? nullptr : &*found;
}

bool on_screen(const std::string &text) { return find_text(text) != nullptr; }

std::string screen_texts()
{
    std::string all;
    for (const Drawn &d : drawn)
        all += (all.empty() ? "" : " | ") + d.text;
    return all;
}

void finger(Uint32 type, float x, float y, SDL_FingerID id)
{
    const float w = static_cast<float>(fake.width), h = static_cast<float>(fake.height);
    float at_x = x, at_y = y; // of the window
    if (fake.turn == 90)
        at_x = w - y, at_y = x;
    else if (fake.turn == 180)
        at_x = w - x, at_y = h - y;
    else if (fake.turn == 270)
        at_x = y, at_y = h - x;
    SDL_Event event = {};
    event.type = type;
    event.tfinger.fingerId = id;
    event.tfinger.x = at_x / w;
    event.tfinger.y = at_y / h;
    ui_event(&event);
}

void tap(float x, float y)
{
    finger(SDL_FINGERDOWN, x, y);
    frame();
    finger(SDL_FINGERUP, x, y);
    frame();
    frame(); // what the tap opened or changed
}

void tap_text(const std::string &text)
{
    const Drawn *found = find_text(text);
    if (found == nullptr) {
        check_failures++;
        std::cerr << "FAILED: \"" << text << "\" is not there to tap: " << screen_texts() << "\n";
        return;
    }
    tap(found->x + found->w / 2, found->y + found->h / 2);
}

bool called(const std::string &call)
{
    auto found = std::find(fake.calls.begin(), fake.calls.end(), call);
    if (found == fake.calls.end())
        return false;
    fake.calls.erase(found);
    return true;
}

size_t calls_left()
{
    for (const std::string &call : fake.calls)
        std::cerr << "a call: " << call << "\n";
    return fake.calls.size();
}
