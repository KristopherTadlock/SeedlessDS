// What the screens and the pop-ups of RetroAchievements both draw.
#pragma once

#include <string>

#include "pictures.h"
#include "widgets.h"

namespace ra {

// The text, or as much of it as fits into `lines` lines with an ellipsis.
std::string fit(const std::string &text, float room, float size, Face face, int lines);

// An achievement's picture. Without one there is a cup on a plate.
void draw_badge(Pictures &pictures, const std::string &url, float x, float y, float size_dp, bool dim = false,
                float radius_dp = 9);
// A person's round picture, or the first letter of the name.
void draw_avatar(Pictures &pictures, const std::string &url, const std::string &name, float x, float y, float size_dp);
void draw_lock(float x, float y, float size_dp, ImU32 color);
void draw_clock(float x, float y, float size_dp, ImU32 color);

constexpr ImU32 with_alpha(ImU32 color, int alpha) { return (color & 0x00ffffff) | static_cast<ImU32>(alpha) << 24; }

}
