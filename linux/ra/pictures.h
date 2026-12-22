// Badges, icons and avatars: from a folder with those of the last times or from
// the server, and only while something shows them.
#pragma once

#include <map>
#include <memory>
#include <string>

#include "png.h"
#include "widgets.h"

namespace ra {

// The textures of a screen or of the pop-ups. For draw() and the main thread.
class Pictures {
public:
    ~Pictures() { clear(); }
    // Before each use of get() for a new frame: frees what is not used any more.
    void begin();
    // 0 while the picture is not there; next_ms() of a screen or app_redraw()
    // see to a new frame when it is.
    ImTextureID get(const std::string &url);
    void clear();
    bool empty() const { return slots_.empty(); }

private:
    struct Slot {
        ImTextureID texture;
        unsigned used;
    };
    std::map<std::string, Slot> slots_;
    unsigned frame_ = 0;
};

// Another number for each picture that came.
unsigned pictures_version();
// Nothing shows pictures any more.
void forget_pictures();
// For the client's thread: asks for no more of them.
void stop_pictures();

// --- for the tests ---
// "Badge_1.png" from ".../Badge/1.png"; empty for what is not to be loaded
std::string picture_name(const std::string &url);
// The oldest files of the folder go when there are many.
void tidy_pictures(const std::string &folder);

}
