#include "widgets.h"

#include <algorithm>
#include <cmath>
#include <cstring>

#include "internal.h"

// --- shapes ---

void fill(float x, float y, float w, float h, ImU32 color, float radius_dp)
{
    ui_list()->AddRectFilled(ImVec2(x, y), ImVec2(x + w, y + h), color, dp(radius_dp));
}

void outline(float x, float y, float w, float h, ImU32 color, float line_dp, float radius_dp)
{
    // the line is inside, as the app's borders are
    float line = std::max(std::floor(dp(line_dp) + 0.5f), 1.0f), half = line / 2;
    ui_list()->AddRect(ImVec2(x + half, y + half), ImVec2(x + w - half, y + h - half), color,
                       std::max(dp(radius_dp) - half, 0.0f), line);
}

void draw_image(ImTextureID texture, float x, float y, float w, float h, float radius_dp)
{
    ui_list()->AddImageRounded(texture, ImVec2(x, y), ImVec2(x + w, y + h), ImVec2(0, 0), ImVec2(1, 1), color::WHITE,
                               dp(radius_dp));
}

// --- text ---

float line_height(float size, Face face) { return font_pixels(face, size); }

static float measure(const std::string &text, float pixels, Face face)
{
    return font_of(face)->CalcTextSizeA(pixels, FLT_MAX, 0, text.data(), text.data() + text.size()).x;
}

float text_width(const std::string &text, float size, Face face) { return measure(text, font_pixels(face, size), face); }

static void put_line(float x, float y, const std::string &text, float pixels, float width, ImU32 color, Face face,
                     bool cut)
{
    // whole pixels keep the letters sharp
    x = std::floor(x + 0.5f);
    y = std::floor(y + 0.5f);
    ui_list()->AddText(font_of(face), pixels, ImVec2(x, y), color, text.data(), text.data() + text.size());
    if (ui_hooks.text != nullptr)
        ui_hooks.text(text, x, y, width, pixels, cut);
}

float draw_text(float x, float y, const std::string &text, float size, ImU32 color, Face face, float room,
                float shrink)
{
    float pixels = font_pixels(face, size);
    float width = measure(text, pixels, face);
    if (room <= 0 || width <= room) {
        put_line(x, y, text, pixels, width, color, face, false);
        return width;
    }
    float smaller = std::max(std::floor(pixels * std::max(room / width, shrink)), 1.0f);
    float down = (pixels - smaller) / 2;
    width = measure(text, smaller, face);
    if (width <= room) {
        put_line(x, y + down, text, smaller, width, color, face, false);
        return width;
    }
    static const char dots[] = "\xe2\x80\xa6";
    const char *rest = nullptr;
    font_of(face)->CalcTextSizeA(smaller, std::max(room - measure(dots, smaller, face), 0.0f), 0, text.data(),
                                 text.data() + text.size(), &rest);
    std::string shorter = text.substr(0, static_cast<size_t>(rest - text.data())) + dots;
    width = measure(shorter, smaller, face);
    put_line(x, y + down, shorter, smaller, width, color, face, true);
    return width;
}

void draw_text_in(float x, float y, float w, float h, const std::string &text, float size, ImU32 color, Face face,
                  float align, float shrink)
{
    float width = std::min(text_width(text, size, face), w);
    draw_text(x + (w - width) * align, y + (h - line_height(size, face)) / 2, text, size, color, face, w, shrink);
}

// --- where a line of Chinese or Japanese ends ---

static unsigned next_letter(const char *&at, const char *end)
{
    const unsigned char first = static_cast<unsigned char>(*at++);
    unsigned letter = first < 0x80 ? first : first < 0xe0 ? first & 0x1fu : first < 0xf0 ? first & 0x0fu : first & 7u;
    while (at < end && (*at & 0xc0) == 0x80)
        letter = letter << 6 | (static_cast<unsigned char>(*at++) & 0x3fu);
    return letter;
}

static bool is_ideograph(unsigned c) { return (c >= 0x2e80 && c <= 0xffef) || c >= 0x20000; }

static bool is_one_of(unsigned c, const char *letters)
{
    for (const char *end = letters + strlen(letters); letters < end;)
        if (next_letter(letters, end) == c)
            return true;
    return false;
}

// Dear ImGui only ends a line at a blank or behind a mark, so a sentence
// without blanks is one word to it. These writings end anywhere, but not in
// front of a closing mark or behind an opening one.
static const char *end_of_line(ImFont *font, float pixels, const char *at, const char *end, float room)
{
    static const char closing[] = ".,;:!?)%\xe3\x80\x81\xe3\x80\x82\xef\xbc\x8c\xef\xbc\x8e\xef\xbc\x9a\xef\xbc\x9b"
        "\xef\xbc\x81\xef\xbc\x9f\xef\xbc\x89\xe3\x80\x91\xe3\x80\x8d\xe3\x80\x8f\xe3\x80\x89\xe3\x80\x8b\xe2\x80\x9d"
        "\xe2\x80\x99\xe2\x80\xa6\xe3\x83\xbc";                    // 、。，．：；！？）】」』〉》”’…ー
    static const char opening[] = "(\xef\xbc\x88\xe3\x80\x90\xe3\x80\x8c\xe3\x80\x8e\xe3\x80\x88\xe3\x80\x8a\xe2\x80\x9c"
        "\xe2\x80\x98";                                                // （【「『〈《“‘
    ImFontBaked *baked = font->GetFontBaked(pixels);
    const float scale = pixels / baked->Size;
    const char *stop = nullptr;
    unsigned before = 0;
    float width = 0;
    for (const char *here = at, *next = at; here < end; here = next) {
        const unsigned c = next_letter(next, end);
        if (here > at && c != ' '
            && (before == ' ' || ((is_ideograph(before) || is_ideograph(c)) && !is_one_of(c, closing)
                                  && !is_one_of(before, opening))))
            stop = here;
        width += baked->GetCharAdvance(static_cast<ImWchar>(c)) * scale;
        if (width > room && c != ' ')
            return stop != nullptr ? stop : here > at ? here : next;
        before = c;
    }
    return end;
}

static bool has_ideographs(const char *at, const char *end)
{
    while (at < end)
        if (is_ideograph(next_letter(at, end)))
            return true;
    return false;
}

float draw_paragraph(float x, float y, float room, const std::string &text, float size, ImU32 color, Face face,
                     float align)
{
    float pixels = font_pixels(face, size), top = y;
    const char *at = text.data(), *end = at + text.size();
    while (at < end) {
        const char *line = std::find(at, end, '\n');
        const char *stop = line;
        if (at < line) {
            stop = has_ideographs(at, line) ? end_of_line(font_of(face), pixels, at, line, std::max(room, pixels))
                                            : font_of(face)->CalcWordWrapPosition(pixels, at, line, std::max(room, pixels));
            if (stop == at) // not even one letter fits
                stop = line;
        }
        std::string part(at, stop);
        while (!part.empty() && part.back() == ' ')
            part.pop_back();
        if (color != 0 && !part.empty()) {
            float width = measure(part, pixels, face);
            put_line(x + std::max(room - width, 0.0f) * align, y, part, pixels, width, color, face, false);
        }
        y += pixels;
        at = stop;
        if (stop == line)
            at++; // the line break
        else
            while (at < end && *at == ' ')
                at++;
    }
    return y - top;
}

// --- icons ---

// Plain shapes on a square of 24, after what the app's Material icons show.
void draw_icon(Icon which, float x, float y, float size_dp, ImU32 color)
{
    ImDrawList *list = ui_list();
    const float unit = dp(size_dp) / 24, line = std::max(2 * unit, 1.0f);
    auto at = [&](float px, float py) { return ImVec2(x + px * unit, y + py * unit); };
    auto stroke = [&](std::initializer_list<ImVec2> points, bool closed = false) {
        for (const ImVec2 &p : points)
            list->PathLineTo(at(p.x, p.y));
        list->PathStroke(color, line, closed ? ImDrawFlags_Closed : 0);
    };
    auto box = [&](float x0, float y0, float x1, float y1, float r) {
        list->AddRectFilled(at(x0, y0), at(x1, y1), color, r * unit);
    };
    auto dot = [&](float cx, float cy, float r) { list->AddCircleFilled(at(cx, cy), r * unit, color); };
    auto ring = [&](float cx, float cy, float r) { list->AddCircle(at(cx, cy), r * unit, color, 0, line); };
    auto arc = [&](float cx, float cy, float r, float from, float to) {
        list->PathArcTo(at(cx, cy), r * unit, from, to);
        list->PathStroke(color, line);
    };
    constexpr float PI = 3.14159265f;

    switch (which) {
    case Icon::PLAY:
        list->AddTriangleFilled(at(8, 5), at(19, 12), at(8, 19), color);
        break;
    case Icon::SETTINGS:
        ring(12, 12, 5.5f);
        for (int i = 0; i < 8; i++) {
            float a = PI * static_cast<float>(i) / 4, c = std::cos(a), s = std::sin(a);
            stroke({ { 12 + 6 * c, 12 + 6 * s }, { 12 + 9 * c, 12 + 9 * s } });
        }
        break;
    case Icon::TUNE:
        stroke({ { 4, 7 }, { 20, 7 } });
        stroke({ { 4, 12 }, { 20, 12 } });
        stroke({ { 4, 17 }, { 20, 17 } });
        dot(15, 7, 2.6f);
        dot(8, 12, 2.6f);
        dot(13, 17, 2.6f);
        break;
    case Icon::SAVE:
        stroke({ { 4, 4 }, { 16, 4 }, { 20, 8 }, { 20, 20 }, { 4, 20 } }, true);
        box(7, 5, 14, 9, 0);
        dot(12, 15, 2.6f);
        break;
    case Icon::FOLDER:
        stroke({ { 3, 5 }, { 9, 5 }, { 11, 8 }, { 21, 8 }, { 21, 19 }, { 3, 19 } }, true);
        break;
    case Icon::BOLT:
        list->AddTriangleFilled(at(13, 2), at(13.5f, 13), at(5, 13), color);
        list->AddTriangleFilled(at(10.5f, 11), at(19, 11), at(11, 22), color);
        break;
    case Icon::TROPHY:
        box(7, 4, 17, 8, 0);
        list->AddTriangleFilled(at(7, 8), at(17, 8), at(12, 16), color);
        arc(7, 7, 3, PI / 2, PI * 1.5f);
        arc(17, 7, 3, -PI / 2, PI / 2);
        box(11, 14, 13, 19, 0);
        box(8, 18, 16, 20, 0);
        break;
    case Icon::LEADERBOARD:
        box(4, 11, 8, 20, 0.8f);
        box(10, 5, 14, 20, 0.8f);
        box(16, 13, 20, 20, 0.8f);
        break;
    case Icon::EDIT:
        stroke({ { 5, 19 }, { 6, 15 }, { 16, 5 }, { 19, 8 }, { 9, 18 } }, true);
        break;
    case Icon::SHOW:
    case Icon::HIDE:
        arc(12, 19.5f, 12, PI * 1.24f, PI * 1.76f);
        arc(12, 4.5f, 12, PI * 0.24f, PI * 0.76f);
        dot(12, 12, 3);
        if (which == Icon::HIDE)
            stroke({ { 5, 4 }, { 19, 20 } });
        break;
    case Icon::SWAP:
        stroke({ { 8, 19 }, { 8, 5 } });
        stroke({ { 5, 8 }, { 8, 5 }, { 11, 8 } });
        stroke({ { 16, 5 }, { 16, 19 } });
        stroke({ { 13, 16 }, { 16, 19 }, { 19, 16 } });
        break;
    case Icon::DASHBOARD:
        box(4, 4, 11, 13, 1);
        box(13, 4, 20, 9, 1);
        box(13, 11, 20, 20, 1);
        box(4, 15, 11, 20, 1);
        break;
    case Icon::MOON: {
        // the outline of a crescent: a circle without another
        list->PathArcTo(at(11.5f, 12.5f), 8.5f * unit, PI * 0.05f, PI * 1.45f);
        list->PathArcTo(at(15.5f, 8.5f), 6.2f * unit, PI * 1.12f, PI * 0.38f);
        list->PathStroke(color, line, ImDrawFlags_Closed);
        break;
    }
    case Icon::HELP:
        ring(12, 12, 9);
        arc(12, 10, 2.6f, PI, PI * 2.35f);
        stroke({ { 13.3f, 12.1f }, { 12, 13.4f }, { 12, 14.6f } });
        dot(12, 17, 1.2f);
        break;
    case Icon::RESTART:
        arc(12, 13, 7, -PI * 0.42f, PI * 1.2f);
        list->AddTriangleFilled(at(12.5f, 2), at(12.5f, 10), at(7.5f, 6), color);
        break;
    case Icon::EXIT:
        stroke({ { 13, 4 }, { 4, 4 }, { 4, 20 }, { 13, 20 } });
        stroke({ { 9, 12 }, { 20, 12 } });
        stroke({ { 16, 8 }, { 20, 12 }, { 16, 16 } });
        break;
    case Icon::WARNING:
        stroke({ { 12, 4 }, { 21, 20 }, { 3, 20 } }, true);
        stroke({ { 12, 10 }, { 12, 14.5f } });
        dot(12, 17.3f, 1.2f);
        break;
    case Icon::CHEVRON:
        stroke({ { 9.5f, 6.5f }, { 15, 12 }, { 9.5f, 17.5f } });
        break;
    case Icon::BACK:
        stroke({ { 20, 12 }, { 4.5f, 12 } });
        stroke({ { 11, 5.5f }, { 4.5f, 12 }, { 11, 18.5f } });
        break;
    case Icon::CHECK:
        stroke({ { 5, 12.5f }, { 10, 17.5f }, { 19.5f, 7 } });
        break;
    case Icon::ADD:
        stroke({ { 12, 5 }, { 12, 19 } });
        [[fallthrough]];
    case Icon::REMOVE:
        stroke({ { 5, 12 }, { 19, 12 } });
        break;
    case Icon::CLOSE:
        stroke({ { 6, 6 }, { 18, 18 } });
        stroke({ { 18, 6 }, { 6, 18 } });
        break;
    case Icon::POINTER:
        list->AddTriangleFilled(at(6, 3), at(6, 20), at(10.4f, 15.8f), color);
        list->AddTriangleFilled(at(6, 3), at(10.4f, 15.8f), at(18.2f, 15), color);
        break;
    case Icon::SHIFT:
        stroke({ { 12, 4 }, { 20, 12 }, { 15.5f, 12 }, { 15.5f, 19 }, { 8.5f, 19 }, { 8.5f, 12 }, { 4, 12 } }, true);
        break;
    }
}

// --- touch ---

bool tapped(float x, float y, float w, float h)
{
    const Pointer &p = pointer();
    if (!ui_tap() || p.start_x < x || p.start_y < y || p.start_x >= x + w || p.start_y >= y + h)
        return false;
    ImVec2 low = ui_list()->GetClipRectMin(), high = ui_list()->GetClipRectMax();
    if (p.start_x < low.x || p.start_y < low.y || p.start_x >= high.x || p.start_y >= high.y)
        return false;
    ui_tap() = false;
    return true;
}

void Scroll::begin(float x, float y, float w, float h, float content_height)
{
    const Pointer &p = pointer();
    x_ = x, y_ = y, w_ = w, h_ = h, content_ = content_height;

    bool inside = p.start_x >= x && p.start_x < x + w && p.start_y >= y && p.start_y < y + h;
    if (p.down && p.dragging && inside) {
        if (!dragging_)
            drag_start_ = offset + (p.y - p.start_y);
        dragging_ = true;
        offset = drag_start_ - (p.y - p.start_y);
    } else {
        dragging_ = false;
    }
    if (show_bottom_ >= 0 && !dragging_) {
        if (show_bottom_ > offset + h)
            offset = show_bottom_ - h;
        if (show_top_ < offset)
            offset = show_top_;
        show_bottom_ = -1;
    }
    offset = std::floor(std::clamp(offset, 0.0f, std::max(content_height - h, 0.0f)));
    ui_list()->PushClipRect(ImVec2(x, y), ImVec2(x + w, y + h), true);
}

void Scroll::end()
{
    ui_list()->PopClipRect();
    if (content_ > h_ + 1) {
        float bar = std::max(h_ * h_ / content_, dp(24));
        float top = y_ + (h_ - bar) * offset / (content_ - h_);
        fill(x_ + w_ - dp(5), top, dp(3), bar, (color::GREEN & 0x00ffffff) | 0x66000000, 1.5f);
    }
}

void Scroll::show(float top, float bottom)
{
    show_top_ = std::max(top, 0.0f);
    show_bottom_ = std::max(bottom, 0.0f);
}

// --- parts of a screen ---

std::vector<Hint> default_hints()
{
    return { { "", tr(STR_common_navigate) }, { tr(STR_button_a), tr(STR_common_accept) },
             { tr(STR_button_b), tr(STR_common_back) } };
}

float draw_hints(float width, float height, const std::vector<Hint> &hints)
{
    const float tall = dp(30), y = height - tall, middle = y + tall / 2;
    float total = 0;
    for (const Hint &hint : hints)
        total += dp(17 + 5 + 16) + text_width(hint.text, 10);
    fill(0, y, width, std::max(dp(1), 1.0f), color::LINE);
    float x = (width - total + dp(16)) / 2;
    for (const Hint &hint : hints) {
        const float r = dp(17) / 2;
        ui_list()->AddCircleFilled(ImVec2(x + r, middle), r, color::SURFACE3);
        if (hint.button.empty()) {
            const float arm = dp(4.5f), half = dp(1.5f);
            fill(x + r - arm, middle - half, arm * 2, half * 2, color::TEXT2);
            fill(x + r - half, middle - arm, half * 2, arm * 2, color::TEXT2);
        } else {
            draw_text_in(x, y, r * 2, tall, hint.button, 9.5f, color::TEXT2, Face::BOLD);
        }
        x += r * 2 + dp(5);
        x += draw_text(x, middle - line_height(10) / 2, hint.text, 10, color::TEXT3) + dp(16);
    }
    return tall;
}

Box scaffold(float width, float height, const std::string &title, const std::string &subtitle,
             const std::vector<Hint> &hints, const std::function<void()> &on_back)
{
    const float bar = dp(50);
    fill(0, 0, width, height, color::BG);
    draw_icon(Icon::BACK, dp(8 + 9), dp(6 + 9), 20, color::TEXT);
    const float x = dp(8 + 38 + 6), room = width - x - dp(16);
    float lines = line_height(16, Face::TITLE) + (subtitle.empty() ? 0 : line_height(9));
    float y = (bar - lines) / 2;
    draw_text(x, y, title, 16, color::TEXT, Face::TITLE, room);
    if (!subtitle.empty())
        draw_text(x, y + line_height(16, Face::TITLE), subtitle, 9, color::TEXT3, Face::TEXT, room);
    fill(0, bar, width, std::max(dp(1), 1.0f), color::LINE);
    float below = draw_hints(width, height, hints);
    if (tapped(0, 0, dp(52), bar) && on_back)
        on_back();
    return { 0, bar + dp(1), width, height - bar - dp(1) - below };
}

// --- rows ---

void RowList::clear()
{
    rows_.clear();
    stops_.clear();
    follow_ = true;
}

void RowList::add(Row row)
{
    if (row.kind != HEADER && (row.kind != CUSTOM || row.open || row.set_number))
        stops_.push_back(static_cast<int>(rows_.size()));
    rows_.push_back(std::move(row));
    // the count is only final once all rows are there: key() and draw() set it
}

void RowList::header(const std::string &title)
{
    Row row{};
    row.kind = HEADER;
    row.title = title;
    add(std::move(row));
}

static void name_row(std::string &title, std::string &text, const std::string &from, const std::string &more)
{
    title = from;
    text = more;
}

void RowList::nav(const std::string &title, const std::string &text, std::function<void()> open,
                  const std::string &value)
{
    Row row{};
    row.kind = NAV;
    name_row(row.title, row.text, title, text);
    row.value = value;
    row.open = std::move(open);
    add(std::move(row));
}

void RowList::toggle(const std::string &title, const std::string &text, bool on, std::function<void(bool)> set)
{
    Row row{};
    row.kind = TOGGLE;
    name_row(row.title, row.text, title, text);
    row.on = on;
    row.set_on = std::move(set);
    add(std::move(row));
}

void RowList::choice(const std::string &title, const std::string &text, const std::vector<std::string> &options,
                     int selected, std::function<void(int)> set)
{
    Row row{};
    row.kind = CHOICE;
    name_row(row.title, row.text, title, text);
    row.options = options;
    row.number = options.empty() ? 0 : std::clamp(selected, 0, static_cast<int>(options.size()) - 1);
    row.value = options.empty() ? "" : options[static_cast<size_t>(row.number)];
    row.set_number = std::move(set);
    add(std::move(row));
}

void RowList::slider(const std::string &title, const std::string &text, int value, int low, int high, int step,
                     const std::string &unit, std::function<void(int)> set)
{
    Row row{};
    row.kind = SLIDER;
    name_row(row.title, row.text, title, text);
    row.number = value;
    row.low = low;
    row.high = high;
    row.step = step;
    row.value = trf(STR_slider_value_unit, value, unit);
    row.set_number = std::move(set);
    add(std::move(row));
}

void RowList::entry(const std::string &title, const std::string &text, const std::string &value, int max_units,
                    bool masked, std::function<void(const std::string &)> set)
{
    Row row{};
    row.kind = ENTRY;
    name_row(row.title, row.text, title, text);
    row.value = value;
    row.masked = masked;
    row.number = max_units;
    row.set_text = std::move(set);
    add(std::move(row));
}

void RowList::custom(float height_dp, std::function<void(const Box &, bool)> draw, std::function<void()> accept,
                     std::function<void(int)> change)
{
    Row row{};
    row.kind = CUSTOM;
    row.height_dp = height_dp;
    row.draw = std::move(draw);
    row.open = std::move(accept);
    row.set_number = std::move(change);
    add(std::move(row));
}

void RowList::disable()
{
    if (!rows_.empty())
        rows_.back().enabled = false;
}

void RowList::select(int index)
{
    cursor_.set_items(static_cast<int>(stops_.size()));
    cursor_.index = std::clamp(index, 0, std::max(cursor_.count() - 1, 0));
    follow_ = true;
}

// The functions that a row calls may build all rows again, so they run as
// copies.
void RowList::activate(int number)
{
    Row row = rows_[static_cast<size_t>(number)];
    if (!row.enabled)
        return;
    switch (row.kind) {
    case NAV:
    case CUSTOM:
        if (row.open)
            row.open();
        break;
    case TOGGLE:
        row.set_on(!row.on);
        break;
    case CHOICE:
        ui_choice(row.title, row.options, row.number, row.set_number);
        break;
    case ENTRY:
        ui_enter_text(row.title, row.value, row.number, row.masked, row.set_text);
        break;
    default:
        break;
    }
    ui_redraw();
}

void RowList::change(int number, int direction)
{
    Row row = rows_[static_cast<size_t>(number)];
    if (!row.enabled || !row.set_number)
        return;
    if (row.kind == CUSTOM) {
        row.set_number(direction);
    } else if (row.kind == SLIDER) {
        int value = std::clamp(row.number + direction * row.step, row.low, row.high);
        if (value != row.number)
            row.set_number(value);
    }
    ui_redraw();
}

MenuCursor::Result RowList::key(int code)
{
    cursor_.set_items(static_cast<int>(stops_.size()));
    if (stops_.empty())
        return key_is_cancel(code) ? MenuCursor::CANCEL : MenuCursor::NONE;
    int row = stops_[static_cast<size_t>(cursor_.index)];
    if (code == KEY_LEFT || code == KEY_RIGHT) {
        change(row, code == KEY_LEFT ? -1 : 1);
        return MenuCursor::NONE;
    }
    MenuCursor::Result result = cursor_.key(code);
    if (result == MenuCursor::MOVED)
        follow_ = true;
    if (result == MenuCursor::ACCEPT) {
        activate(row);
        return MenuCursor::NONE;
    }
    return result == MenuCursor::MOVED ? MenuCursor::NONE : result;
}

static constexpr float SIDE = 18, PAD_X = 14, PAD_Y = 11, GAP = 5, HEADER_TOP = 20, HEADER_BOTTOM = 9;
static constexpr float TITLE_SIZE = 13.5f, TEXT_SIZE = 11.5f, VALUE_SIZE = 12.5f, HEADER_SIZE = 10;

float RowList::height(const Row &row, float width) const
{
    if (row.kind == HEADER)
        return dp(HEADER_TOP + HEADER_BOTTOM) + line_height(HEADER_SIZE, Face::BOLD);
    if (row.kind == CUSTOM)
        return dp(row.height_dp + GAP);
    // what stands at the right side
    float side = row.kind == TOGGLE ? dp(44) : row.kind == SLIDER ? dp(32 * 2 + 56) : row.kind == ENTRY ? dp(150)
        : row.kind == CHOICE ? dp(150) : row.value.empty() ? dp(19) : dp(120);
    float room = width - dp(PAD_X * 2 + 12) - side;
    float inner = draw_paragraph(0, 0, room, row.title, TITLE_SIZE, 0);
    if (!row.text.empty())
        inner += dp(2) + draw_paragraph(0, 0, room, row.text, TEXT_SIZE, 0);
    return std::max(inner, dp(row.kind == SLIDER ? 32 : 20)) + dp(PAD_Y * 2 + GAP);
}

// Colours of a row that cannot be used have 40 % of their strength.
static ImU32 faded(ImU32 color, bool enabled)
{
    return enabled ? color : (color & 0x00ffffff) | static_cast<ImU32>(static_cast<float>(color >> 24) * 0.4f) << 24;
}

void RowList::draw_row(int number, const Box &place, bool selected)
{
    const Row &row = rows_[static_cast<size_t>(number)];
    const float x = place.x, w = place.w, y = place.y;
    if (row.kind == HEADER) {
        draw_text(x + dp(2), y + dp(HEADER_TOP), row.title, HEADER_SIZE, color::TEXT3, Face::BOLD, w);
        return;
    }
    const float h = place.h - dp(GAP);
    if (row.kind == CUSTOM) {
        std::function<void(const Box &, bool)> draw = row.draw;
        draw({ x, y, w, h }, selected);
        return;
    }
    const float middle = y + h / 2, right = x + w - dp(PAD_X);
    fill(x, y, w, h, color::SURFACE, 12);
    if (selected)
        outline(x, y, w, h, color::RED, 2, 12);

    float side = 0;
    switch (row.kind) {
    case TOGGLE: {
        side = dp(44);
        const float r = dp(25) / 2, knob = dp(19) / 2;
        fill(right - side, middle - r, side, r * 2, faded(row.on ? color::GREEN : color::SWITCH_OFF, row.enabled), 12.5f);
        ui_list()->AddCircleFilled(ImVec2(row.on ? right - r : right - side + r, middle), knob,
                                   faded(color::WHITE, row.enabled));
        break;
    }
    case SLIDER: {
        side = dp(32 * 2 + 56);
        const float size = dp(32), top = middle - size / 2;
        fill(right - side, top, size, size, color::SURFACE2, 9);
        fill(right - size, top, size, size, color::SURFACE2, 9);
        draw_icon(Icon::REMOVE, right - side + dp(8), top + dp(8), 16,
                  faded(color::TEXT, row.enabled && row.number > row.low));
        draw_icon(Icon::ADD, right - size + dp(8), top + dp(8), 16, faded(color::TEXT, row.enabled && row.number < row.high));
        draw_text_in(right - side + size, top, side - size * 2, size, row.value, 13, faded(color::GREEN, row.enabled),
                     Face::BOLD);
        break;
    }
    case ENTRY: {
        side = dp(150);
        fill(right - side, middle - dp(16), side, dp(32), color::SURFACE2, 10);
        std::string shown = row.value;
        if (row.masked) {
            shown.clear();
            for (char c : row.value)
                if ((c & 0xc0) != 0x80)
                    shown += "\xe2\x80\xa2";
        }
        draw_text_in(right - side + dp(10), middle - dp(16), side - dp(20), dp(32), shown, 13,
                     faded(color::TEXT, row.enabled), Face::TEXT, 0);
        break;
    }
    default: {
        const float arrow = row.kind == CHOICE ? 17 : 19;
        draw_icon(Icon::CHEVRON, right - dp(arrow), middle - dp(arrow) / 2, arrow, faded(color::TEXT3, row.enabled));
        side = row.kind == CHOICE ? dp(150) : row.value.empty() ? dp(19) : dp(120);
        draw_text_in(right - side, y, side - dp(arrow + 3), h, row.value, VALUE_SIZE, faded(color::GREEN, row.enabled),
                     Face::BOLD, 1);
        break;
    }
    }
    const float room = w - dp(PAD_X * 2 + 12) - side;
    float text = draw_paragraph(0, 0, room, row.title, TITLE_SIZE, 0);
    if (!row.text.empty())
        text += dp(2) + draw_paragraph(0, 0, room, row.text, TEXT_SIZE, 0);
    float top = middle - text / 2;
    top += draw_paragraph(x + dp(PAD_X), top, room, row.title, TITLE_SIZE, faded(color::TEXT, row.enabled));
    if (!row.text.empty())
        draw_paragraph(x + dp(PAD_X), top + dp(2), room, row.text, TEXT_SIZE, faded(color::TEXT3, row.enabled));
}

void RowList::draw(const Box &place)
{
    const float x = place.x + dp(SIDE), w = place.w - dp(SIDE * 2);
    cursor_.set_items(static_cast<int>(stops_.size()));
    int current = stops_.empty() ? -1 : stops_[static_cast<size_t>(cursor_.index)];

    std::vector<float> tops(rows_.size() + 1);
    tops[0] = dp(6);
    for (size_t i = 0; i < rows_.size(); i++)
        tops[i + 1] = tops[i] + height(rows_[i], w);
    if (follow_ && current >= 0) {
        size_t first = static_cast<size_t>(current);
        // with the headers right above it, and the rows that have no cursor
        // before the first and behind the last one
        while (first > 0 && rows_[first - 1].kind == HEADER)
            first--;
        bool last = cursor_.index == cursor_.count() - 1;
        scroll_.show(cursor_.index == 0 ? 0 : tops[first],
                     last ? tops.back() + dp(6) : tops[static_cast<size_t>(current) + 1]);
        // the row itself is more important than what is around it
        if (last && tops.back() + dp(6) - tops[first] > place.h)
            scroll_.show(tops[first], tops[static_cast<size_t>(current) + 1]);
        follow_ = false;
    }

    int touched = -1, direction = 0;
    scroll_.begin(place.x, place.y, place.w, place.h, tops.back() + dp(6));
    for (size_t i = 0; i < rows_.size(); i++) {
        float y = place.y + tops[i] - scroll_.offset, h = tops[i + 1] - tops[i];
        if (y + h < place.y || y > place.y + place.h)
            continue;
        const bool stops = std::find(stops_.begin(), stops_.end(), static_cast<int>(i)) != stops_.end();
        if (stops && rows_[i].kind == SLIDER) {
            // a little more room than the buttons have
            float right = x + w - dp(PAD_X);
            if (tapped(right - dp(124), y, dp(40), h))
                direction = -1;
            else if (tapped(right - dp(36), y, dp(40), h))
                direction = 1;
            if (direction != 0)
                touched = static_cast<int>(i);
        }
        draw_row(static_cast<int>(i), { x, y, w, h }, static_cast<int>(i) == current);
        if (stops && tapped(x, y, w, h))
            touched = static_cast<int>(i);
    }
    scroll_.end();
    if (touched < 0)
        return;
    cursor_.index = static_cast<int>(std::find(stops_.begin(), stops_.end(), touched) - stops_.begin());
    if (direction != 0)
        change(touched, direction);
    else
        activate(touched);
}
