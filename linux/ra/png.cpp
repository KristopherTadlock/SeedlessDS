#include "png.h"

#include <algorithm>
#include <cstdlib>
#include <cstring>

#include <zlib.h>

namespace ra {

static constexpr int MOST_PIXELS = 1024;

static uint32_t big(const uint8_t *at)
{
    return static_cast<uint32_t>(at[0]) << 24 | static_cast<uint32_t>(at[1]) << 16 | static_cast<uint32_t>(at[2]) << 8
        | at[3];
}

static uint8_t paeth(int a, int b, int c)
{
    const int p = a + b - c, pa = abs(p - a), pb = abs(p - b), pc = abs(p - c);
    return static_cast<uint8_t>(pa <= pb && pa <= pc ? a : pb <= pc ? b : c);
}

// Undoes the filter of each row; a row has a byte with its filter before it.
static bool unfilter(std::vector<uint8_t> &rows, size_t height, size_t row_bytes, size_t step)
{
    std::vector<uint8_t> zero(row_bytes);
    const uint8_t *above = zero.data();
    for (size_t y = 0; y < height; y++) {
        uint8_t *row = rows.data() + y * (row_bytes + 1);
        const uint8_t filter = *row++;
        if (filter > 4)
            return false;
        for (size_t x = 0; x < row_bytes; x++) {
            const int a = x >= step ? row[x - step] : 0, b = above[x], c = x >= step ? above[x - step] : 0;
            const int add = filter == 0 ? 0 : filter == 1 ? a : filter == 2 ? b : filter == 3 ? (a + b) / 2 : paeth(a, b, c);
            row[x] = static_cast<uint8_t>(row[x] + add);
        }
        above = row;
    }
    return true;
}

bool decode_png(const std::string &data, Image &image)
{
    static const uint8_t signature[] = { 0x89, 'P', 'N', 'G', '\r', '\n', 0x1a, '\n' };
    const uint8_t *at = reinterpret_cast<const uint8_t *>(data.data()), *const end = at + data.size();
    if (data.size() < 8 + 25 || memcmp(at, signature, 8) != 0)
        return false;
    at += 8;

    int width = 0, height = 0, depth = 0, kind = -1;
    uint8_t palette[256][4] = {};
    size_t colors = 0;
    int clear[3] = { -1, -1, -1 };  // the one colour that is transparent
    std::string packed;
    for (bool last = false; !last;) {
        if (end - at < 12)
            return false;
        const uint32_t size = big(at);
        const uint8_t *name = at + 4, *body = at + 8;
        if (size > static_cast<size_t>(end - at) - 12)
            return false;
        at = body + size + 4;
        if (memcmp(name, "IHDR", 4) == 0) {
            if (size != 13 || kind >= 0)
                return false;
            const uint32_t w = big(body), h = big(body + 4);
            if (w == 0 || h == 0 || w > MOST_PIXELS || h > MOST_PIXELS || body[10] != 0 || body[11] != 0 || body[12] != 0)
                return false;
            width = static_cast<int>(w);
            height = static_cast<int>(h);
            depth = body[8];
            kind = body[9];
        } else if (memcmp(name, "PLTE", 4) == 0) {
            colors = std::min<size_t>(size / 3, 256);
            for (size_t i = 0; i < colors; i++) {
                memcpy(palette[i], body + i * 3, 3);
                palette[i][3] = 255;
            }
        } else if (memcmp(name, "tRNS", 4) == 0) {
            for (uint32_t i = 0; kind == 3 && i < std::min<size_t>(size, colors); i++)
                palette[i][3] = body[i];
            for (uint32_t i = 0; kind != 3 && i < 3 && i * 2 + 1 < size; i++)
                clear[i] = body[i * 2] << 8 | body[i * 2 + 1];
        } else if (memcmp(name, "IDAT", 4) == 0) {
            packed.append(reinterpret_cast<const char *>(body), size);
        } else if (memcmp(name, "IEND", 4) == 0) {
            last = true;
        }
    }

    const int channels = kind == 0 || kind == 3 ? 1 : kind == 2 ? 3 : kind == 4 ? 2 : kind == 6 ? 4 : 0;
    const bool small = depth == 1 || depth == 2 || depth == 4;
    if (channels == 0 || (kind == 3 && colors == 0)
        || !(depth == 8 || (depth == 16 && kind != 3) || (small && channels == 1)))
        return false;
    const size_t bits = static_cast<size_t>(channels * depth), columns = static_cast<size_t>(width);
    const size_t row_bytes = (columns * bits + 7) / 8, lines = static_cast<size_t>(height);
    std::vector<uint8_t> rows(lines * (row_bytes + 1));
    uLongf unpacked = static_cast<uLongf>(rows.size());
    const int result = uncompress(rows.data(), &unpacked, reinterpret_cast<const Bytef *>(packed.data()),
                                  static_cast<uLong>(packed.size()));
    // more data than the picture needs is not a reason to show nothing
    if ((result != Z_OK && result != Z_BUF_ERROR) || unpacked != rows.size()
        || !unfilter(rows, lines, row_bytes, std::max<size_t>(bits / 8, 1)))
        return false;

    image.width = width;
    image.height = height;
    image.pixels.resize(columns * lines * 4);
    uint8_t *out = image.pixels.data();
    for (size_t y = 0; y < lines; y++) {
        const uint8_t *row = rows.data() + y * (row_bytes + 1) + 1;
        for (size_t x = 0; x < columns; x++, out += 4) {
            int value[4] = {};
            for (int c = 0; c < channels; c++) {
                const size_t place = x * bits + static_cast<size_t>(c * depth);
                if (depth == 16)
                    value[c] = row[place / 8] << 8 | row[place / 8 + 1];
                else
                    value[c] = row[place / 8] >> (8 - depth - static_cast<int>(place % 8)) & ((1 << depth) - 1);
            }
            if (kind == 3) {
                memcpy(out, palette[value[0]], 4);
                continue;
            }
            const int most = (1 << depth) - 1, shown = kind == 2 || kind == 6 ? 3 : 1;
            bool is_clear = channels == shown && clear[0] >= 0;
            for (int c = 0; c < shown; c++)
                is_clear = is_clear && value[c] == clear[c];
            for (int c = 0; c < 3; c++)
                out[c] = static_cast<uint8_t>(value[shown == 3 ? c : 0] * 255 / most);
            out[3] = channels > shown ? static_cast<uint8_t>(value[shown] * 255 / most) : is_clear ? 0 : 255;
        }
    }
    return true;
}

void shrink(Image &image, int side)
{
    while (std::max(image.width, image.height) > side && image.width > 1 && image.height > 1) {
        const int width = image.width / 2, height = image.height / 2;
        const size_t stride = static_cast<size_t>(image.width) * 4;
        std::vector<uint8_t> half(static_cast<size_t>(width) * static_cast<size_t>(height) * 4);
        uint8_t *out = half.data();
        for (int y = 0; y < height; y++)
            for (int x = 0; x < width; x++)
                for (int c = 0; c < 4; c++) {
                    const uint8_t *in = image.pixels.data() + static_cast<size_t>(y) * 2 * stride + static_cast<size_t>(x) * 8 + c;
                    *out++ = static_cast<uint8_t>((in[0] + in[4] + in[stride] + in[stride + 4] + 2) / 4);
                }
        image = { width, height, std::move(half) };
    }
}

}
