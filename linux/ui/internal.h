// Between the files of this folder.
#pragma once

#include <SDL.h>

#include "imgui.h"
#include "widgets.h"

// --- font.cpp ---
bool fonts_start();     // after ImGui::CreateContext()
void fonts_stop();      // after ImGui::DestroyContext()
ImFont *font_of(Face face);
// ImGui's size of a font is the height of its line; the app's is that of the em.
float font_pixels(Face face, float size);

// --- ui.cpp ---
void ui_set_scale(float width, float height);
Pointer &ui_pointer();
bool &ui_tap();
ScreenPtr make_game_menu();     // game_menu.cpp

// --- text_entry.cpp ---
bool text_entry_event(Screen *top, const SDL_Event *event);

// --- for the tests ---
struct UiHooks {
    // Without a display: no OpenGL is used, and the texts can be looked at.
    bool no_renderer;
    void (*text)(const std::string &text, float x, float y, float w, float h, bool cut);
    const char *fonts, *cjk_font;   // a folder and a file
};
extern UiHooks ui_hooks;
