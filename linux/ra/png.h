// The pictures of RetroAchievements: badges of 64 pixels, icons of 96 and
// avatars of 128, all of them PNG files.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace ra {

struct Image {
    int width = 0, height = 0;
    std::vector<uint8_t> pixels; // red, green, blue and alpha
};

// All kinds of PNG but interlaced ones, up to 1024 pixels wide and high. The
// data come from a server: false for everything that is not as it should be.
bool decode_png(const std::string &data, Image &image);

// Half as large until no side is longer than `side`.
void shrink(Image &image, int side);

}
