#include "draw.h"

namespace ra {

std::string fit(const std::string &text, float room, float size, Face face, int lines)
{
    const float most = draw_paragraph(0, 0, room, "A", size, 0, face) * (static_cast<float>(lines) + 0.5f);
    if (draw_paragraph(0, 0, room, text, size, 0, face) < most)
        return text;
    size_t low = 0, high = text.size(); // `low` bytes fit
    while (low + 1 < high) {
        size_t middle = (low + high) / 2;
        while (middle > low && (text[middle] & 0xc0) == 0x80)
            middle--;
        if (middle == low)
            break;
        if (draw_paragraph(0, 0, room, text.substr(0, middle) + "\xe2\x80\xa6", size, 0, face) < most)
            low = middle;
        else
            high = middle;
    }
    while (low > 0 && text[low - 1] == ' ')
        low--;
    return text.substr(0, low) + "\xe2\x80\xa6";
}

void draw_badge(Pictures &pictures, const std::string &url, float x, float y, float size_dp, bool dim, float radius_dp)
{
    const float size = dp(size_dp);
    const ImTextureID texture = pictures.get(url);
    if (texture == 0) {
        fill(x, y, size, size, color::SURFACE2, radius_dp);
        draw_icon(Icon::TROPHY, x + size / 4, y + size / 4, size_dp / 2, color::TEXT3);
        return;
    }
    ui_list()->AddImageRounded(texture, ImVec2(x, y), ImVec2(x + size, y + size), ImVec2(0, 0), ImVec2(1, 1),
                               with_alpha(color::WHITE, dim ? 115 : 255), dp(radius_dp));
}

void draw_avatar(Pictures &pictures, const std::string &url, const std::string &name, float x, float y, float size_dp)
{
    const float size = dp(size_dp);
    const ImTextureID texture = pictures.get(url);
    if (texture != 0) {
        draw_image(texture, x, y, size, size, size_dp / 2);
        return;
    }
    fill(x, y, size, size, color::SURFACE3, size_dp / 2);
    size_t end = 1;
    while (end < name.size() && (name[end] & 0xc0) == 0x80)
        end++;
    if (!name.empty())
        draw_text_in(x, y, size, size, name.substr(0, end), size_dp * 0.45f, color::TEXT2, Face::BOLD);
}

void draw_lock(float x, float y, float size_dp, ImU32 color)
{
    static constexpr float PI = 3.14159265f;
    const float s = dp(size_dp);
    fill(x + s * 0.2f, y + s * 0.42f, s * 0.6f, s * 0.46f, color, size_dp * 0.08f);
    ui_list()->PathArcTo(ImVec2(x + s * 0.5f, y + s * 0.36f), s * 0.19f, PI, PI * 2);
    ui_list()->PathLineTo(ImVec2(x + s * 0.69f, y + s * 0.46f));
    ui_list()->PathStroke(color, s * 0.09f);
    ui_list()->AddLine(ImVec2(x + s * 0.31f, y + s * 0.34f), ImVec2(x + s * 0.31f, y + s * 0.46f), color, s * 0.09f);
}

void draw_clock(float x, float y, float size_dp, ImU32 color)
{
    const float s = dp(size_dp), line = s * 0.1f;
    const ImVec2 middle(x + s * 0.5f, y + s * 0.56f);
    ui_list()->AddCircle(middle, s * 0.34f, color, 0, line);
    ui_list()->AddLine(middle, ImVec2(middle.x, middle.y - s * 0.2f), color, line);
    ui_list()->AddLine(ImVec2(x + s * 0.38f, y + s * 0.08f), ImVec2(x + s * 0.62f, y + s * 0.08f), color, line);
}

}
