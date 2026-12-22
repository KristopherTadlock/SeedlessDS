// PNG files for the tests.
#pragma once

#include <cstdint>
#include <string>

#include <zlib.h>

inline void put(std::string &out, uint32_t value)
{
    for (int shift = 24; shift >= 0; shift -= 8)
        out += static_cast<char>(value >> shift);
}

inline std::string chunk(const char *type, const std::string &data)
{
    std::string out, body = type + data;
    put(out, static_cast<uint32_t>(data.size()));
    out += body;
    put(out, static_cast<uint32_t>(crc32(0, reinterpret_cast<const Bytef *>(body.data()), static_cast<uInt>(body.size()))));
    return out;
}

inline std::string packed(const std::string &data)
{
    uLongf size = compressBound(data.size());
    std::string out(size, '\0');
    compress(reinterpret_cast<Bytef *>(out.data()), &size, reinterpret_cast<const Bytef *>(data.data()), data.size());
    out.resize(size);
    return out;
}

inline std::string png(uint32_t width, uint32_t height, int depth, int kind, const std::string &rows,
                       const std::string &more = "", int interlaced = 0)
{
    std::string header;
    put(header, width);
    put(header, height);
    header += { static_cast<char>(depth), static_cast<char>(kind), 0, 0, static_cast<char>(interlaced) };
    const std::string data = packed(rows);
    // in two parts, as larger files have it
    return "\x89PNG\r\n\x1a\n" + chunk("IHDR", header) + more + chunk("IDAT", data.substr(0, 3))
        + chunk("IDAT", data.substr(3)) + chunk("IEND", "");
}
