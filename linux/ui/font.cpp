#include "internal.h"

#include <cmath>
#include <cstdio>
#include <cstring>

#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

#ifndef SEEDLESS_DATA_DIR
#define SEEDLESS_DATA_DIR "/usr/share/seedlessds"
#endif
#ifndef SEEDLESS_CJK_FONT
#define SEEDLESS_CJK_FONT "/usr/share/fonts/thimsy/NotoSansCJK-Regular.ttc"
#endif

// Chinese texts, and names of games in the languages that the app's fonts lack.
static constexpr ImU32 CJK_JAPANESE = 0, CJK_SIMPLIFIED = 2;
UiHooks ui_hooks = { false, nullptr, SEEDLESS_DATA_DIR "/fonts", SEEDLESS_CJK_FONT };

static constexpr float LOAD_SIZE = 16; // only a reference: 1.92 draws every size as it is needed

namespace {
struct File {
    void *data = MAP_FAILED;
    size_t size = 0;
};
struct Loaded {
    ImFont *font = nullptr;
    float line = 1.2f; // the height of a line for an em of 1
};
}

// A font stays in the file cache instead of the program's memory: only the
// parts of the glyphs that are drawn are read, of 19 MB for the CJK font.
static File files[4];
static Loaded fonts[3];

static File map_file(const char *path)
{
    File file;
    struct stat info;
    int handle = open(path, O_RDONLY | O_CLOEXEC);
    if (handle < 0)
        return file;
    if (fstat(handle, &info) == 0 && info.st_size > 512 && info.st_size < 1 << 30) {
        file.size = static_cast<size_t>(info.st_size);
        file.data = mmap(nullptr, file.size, PROT_READ, MAP_PRIVATE, handle, 0);
    }
    close(handle);
    return file;
}

static unsigned read16(const unsigned char *at) { return static_cast<unsigned>(at[0] << 8 | at[1]); }
static unsigned read32(const unsigned char *at) { return read16(at) << 16 | read16(at + 2); }

// (ascender - descender) / em, or 0 for a file that is not a font
static float line_of(const File &file, unsigned number)
{
    const unsigned char *data = static_cast<const unsigned char *>(file.data);
    size_t start = 0;
    if (memcmp(data, "ttcf", 4) == 0) {
        if (number >= read32(data + 8) || 12 + number * 4 + 4 > file.size)
            return 0;
        start = read32(data + 12 + number * 4);
    } else if (number != 0) {
        return 0;
    }
    if (start + 12 > file.size)
        return 0;
    unsigned em = 0;
    int height = 0;
    for (unsigned i = 0, count = read16(data + start + 4); i < count; i++) {
        size_t entry = start + 12 + i * 16;
        if (entry + 16 > file.size)
            return 0;
        size_t at = read32(data + entry + 8);
        if (at + 36 > file.size)
            continue;
        if (memcmp(data + entry, "head", 4) == 0)
            em = read16(data + at + 18);
        else if (memcmp(data + entry, "hhea", 4) == 0)
            height = static_cast<int16_t>(read16(data + at + 4)) - static_cast<int16_t>(read16(data + at + 6));
    }
    return em != 0 && height > 0 ? static_cast<float>(height) / static_cast<float>(em) : 0;
}

bool fonts_start()
{
    static const char *const names[] = { "manrope-500.ttf", "manrope-700.ttf", "space_grotesk-600.ttf" };
    ImFontAtlas *atlas = ImGui::GetIO().Fonts;
    const unsigned cjk_number = tr_is_chinese() ? CJK_SIMPLIFIED : CJK_JAPANESE;

    atlas->Flags |= ImFontAtlasFlags_NoMouseCursors;
    atlas->TexMinWidth = 256;
    files[3] = map_file(ui_hooks.cjk_font);
    float cjk_line = files[3].data != MAP_FAILED ? line_of(files[3], cjk_number) : 0;

    for (int i = 0; i < 3; i++) {
        const std::string path = std::string(ui_hooks.fonts) + "/" + names[i];
        files[i] = map_file(path.c_str());
        float line = files[i].data != MAP_FAILED ? line_of(files[i], 0) : 0;
        ImFontConfig config;
        config.FontDataOwnedByAtlas = false;
        fonts[i] = Loaded();
        if (line > 0)
            fonts[i].font = atlas->AddFontFromMemoryTTF(files[i].data, static_cast<int>(files[i].size), LOAD_SIZE,
                                                        &config);
        if (fonts[i].font == nullptr) {
            // an incomplete package: Dear ImGui's own font, so that the menu works
            fprintf(stderr, "seedlessds: cannot use the font %s\n", path.c_str());
            fonts[i].font = atlas->AddFontDefault();
            line = 1.2f;
        }
        fonts[i].line = line;
        if (fonts[i].font == nullptr)
            return false;
        if (cjk_line > 0) {
            ImFontConfig more;
            more.FontDataOwnedByAtlas = false;
            more.MergeMode = true;
            more.FontNo = cjk_number;
            more.ExtraSizeScale = cjk_line / line; // the same em
            atlas->AddFontFromMemoryTTF(files[3].data, static_cast<int>(files[3].size), LOAD_SIZE, &more);
        }
    }
    return true;
}

void fonts_stop()
{
    for (File &file : files) {
        if (file.data != MAP_FAILED)
            munmap(file.data, file.size);
        file = File();
    }
    for (Loaded &font : fonts)
        font = Loaded();
}

ImFont *font_of(Face face) { return fonts[static_cast<int>(face)].font; }

float font_pixels(Face face, float size)
{
    return std::floor(dp(size) * fonts[static_cast<int>(face)].line + 0.5f);
}
