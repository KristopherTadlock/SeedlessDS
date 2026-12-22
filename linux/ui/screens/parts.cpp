#include <algorithm>
#include <cmath>
#include <initializer_list>

#include "screens.h"

// --- shapes ---

void draw_symbol(Symbol symbol, float x, float y, float size_dp, ImU32 color)
{
    ImDrawList *list = ui_list();
    const float unit = dp(size_dp) / 24, line = std::max(2 * unit, 1.0f);
    auto at = [&](float px, float py) { return ImVec2(x + px * unit, y + py * unit); };
    auto stroke = [&](std::initializer_list<ImVec2> points, bool closed = false) {
        for (const ImVec2 &p : points)
            list->PathLineTo(at(p.x, p.y));
        list->PathStroke(color, line, closed ? ImDrawFlags_Closed : 0);
    };
    auto box = [&](float x0, float y0, float x1, float y1) { list->AddRectFilled(at(x0, y0), at(x1, y1), color); };
    auto dot = [&](float cx, float cy, float r) { list->AddCircleFilled(at(cx, cy), r * unit, color); };
    auto frame = [&](float x0, float y0, float x1, float y1, float r) {
        outline(x + x0 * unit, y + y0 * unit, (x1 - x0) * unit, (y1 - y0) * unit, color, size_dp / 12, r * size_dp / 24);
    };

    switch (symbol) {
    case Symbol::FILM:
        frame(3, 4, 21, 20, 1);
        for (int i = 0; i < 3; i++) {
            const float top = 6.5f + 4 * static_cast<float>(i);
            box(6, top, 8, top + 2);
            box(16, top, 18, top + 2);
        }
        break;
    case Symbol::MONITOR:
        frame(2, 4, 22, 17, 1.5f);
        box(11, 17, 13, 20);
        box(7, 19, 17, 21);
        break;
    case Symbol::DPAD:
        box(9, 3, 15, 21);
        box(3, 9, 21, 15);
        break;
    case Symbol::GAMEPAD:
        frame(2, 6, 22, 18, 5);
        box(6, 11, 11, 13);
        box(7.5f, 9.5f, 9.5f, 14.5f);
        dot(15, 13.5f, 1.3f);
        dot(18, 10.5f, 1.3f);
        break;
    case Symbol::SPEAKER:
        for (const ImVec2 &p : { ImVec2(3, 9), ImVec2(7, 9), ImVec2(12, 4), ImVec2(12, 20), ImVec2(7, 15), ImVec2(3, 15) })
            list->PathLineTo(at(p.x, p.y));
        list->PathFillConvex(color);
        list->PathArcTo(at(12, 12), 4 * unit, -1.1f, 1.1f);
        list->PathStroke(color, line);
        list->PathArcTo(at(12, 12), 8 * unit, -1.1f, 1.1f);
        list->PathStroke(color, line);
        break;
    case Symbol::CHIP:
        frame(5, 5, 19, 19, 1);
        box(9, 9, 15, 15);
        for (float place : { 9.0f, 13.0f }) {
            box(place, 2, place + 2, 5);
            box(place, 19, place + 2, 22);
            box(2, place, 5, place + 2);
            box(19, place, 22, place + 2);
        }
        break;
    case Symbol::PAPER:
        stroke({ { 5, 3 }, { 14, 3 }, { 19, 8 }, { 19, 21 }, { 5, 21 } }, true);
        stroke({ { 8, 12 }, { 16, 12 } });
        stroke({ { 8, 16 }, { 16, 16 } });
        break;
    case Symbol::TRASH:
        stroke({ { 4, 6.5f }, { 20, 6.5f } });
        stroke({ { 9, 6 }, { 9, 3.5f }, { 15, 3.5f }, { 15, 6 } });
        stroke({ { 6.5f, 7 }, { 7.5f, 20.5f }, { 16.5f, 20.5f }, { 17.5f, 7 } });
        break;
    case Symbol::KEYBOARD:
        frame(2, 5, 22, 19, 1.5f);
        for (float place : { 6.0f, 10.0f, 14.0f, 18.0f }) {
            dot(place, 9, 1);
            dot(place, 12.5f, 1);
        }
        box(8, 15, 16, 16.5f);
        break;
    case Symbol::CODE:
        stroke({ { 8.5f, 6.5f }, { 3.5f, 12 }, { 8.5f, 17.5f } });
        stroke({ { 15.5f, 6.5f }, { 20.5f, 12 }, { 15.5f, 17.5f } });
        break;
    case Symbol::DOWNLOAD:
        stroke({ { 12, 4 }, { 12, 15 } });
        stroke({ { 7, 10.5f }, { 12, 15.5f }, { 17, 10.5f } });
        stroke({ { 5, 20 }, { 19, 20 } });
        break;
    case Symbol::INFO:
        list->AddCircle(at(12, 12), 9 * unit, color, 0, line);
        dot(12, 7.8f, 1.2f);
        box(11, 10.5f, 13, 17);
        break;
    case Symbol::UP:
        stroke({ { 6.5f, 14.5f }, { 12, 9 }, { 17.5f, 14.5f } });
        break;
    case Symbol::DOWN:
        stroke({ { 6.5f, 9.5f }, { 12, 15 }, { 17.5f, 9.5f } });
        break;
    }
}

void draw_picture(const Picture &picture, float x, float y, float size_dp, ImU32 color)
{
    if (picture.is_symbol)
        draw_symbol(picture.symbol, x, y, size_dp, color);
    else
        draw_icon(picture.icon, x, y, size_dp, color);
}

ImU32 faint(ImU32 color, float strength)
{
    return (color & 0x00ffffff) | static_cast<ImU32>(static_cast<float>(color >> 24) * strength) << 24;
}

void draw_badge(const Picture &picture, float x, float y, float size_dp, ImU32 color)
{
    const float inner = size_dp * 0.55f, space = dp(size_dp - inner) / 2;
    fill(x, y, dp(size_dp), dp(size_dp), faint(color, 0.15f), 11);
    draw_picture(picture, x + space, y + space, inner, color);
}

void draw_switch(float right, float middle, bool on)
{
    const float wide = dp(44), r = dp(25) / 2;
    fill(right - wide, middle - r, wide, r * 2, on ? color::GREEN : color::SWITCH_OFF, 12.5f);
    ui_list()->AddCircleFilled(ImVec2(on ? right - r : right - wide + r, middle), dp(19) / 2, color::WHITE);
}

Box centered(const Box &place, float max_dp)
{
    const float w = std::min(place.w, dp(max_dp));
    return { place.x + std::floor((place.w - w) / 2), place.y, w, place.h };
}

int draw_segments(const Box &place, const std::vector<std::string> &names, int selected)
{
    int touched = -1;
    fill(place.x, place.y, place.w, place.h, color::SURFACE, 11);
    outline(place.x, place.y, place.w, place.h, color::LINE, 1, 11);
    const float edge = dp(3), w = (place.w - edge * 2) / static_cast<float>(names.size()), h = place.h - edge * 2;
    for (size_t i = 0; i < names.size(); i++) {
        const float x = place.x + edge + w * static_cast<float>(i), y = place.y + edge;
        const bool active = static_cast<int>(i) == selected;
        if (active)
            fill(x, y, w, h, color::GREEN, 9);
        draw_text_in(x + dp(6), y, w - dp(12), h, names[i], 11, active ? color::WHITE : color::TEXT3, Face::BOLD);
        if (tapped(x, place.y, w, place.h))
            touched = static_cast<int>(i);
    }
    return touched;
}

int draw_tabs(const Box &place, const std::vector<std::string> &names, int selected)
{
    std::vector<float> starts(names.size() + 1);
    for (size_t i = 0; i < names.size(); i++)
        starts[i + 1] = starts[i] + text_width(names[i], 12, Face::BOLD) + dp(28);
    const size_t chosen = static_cast<size_t>(selected);
    const float all = starts.back(), middle = (starts[chosen] + starts[chosen + 1]) / 2;
    const float shift = all <= place.w ? (all - place.w) / 2 : std::clamp(middle - place.w / 2, 0.0f, all - place.w);
    int touched = -1;
    for (size_t i = 0; i < names.size(); i++) {
        const float x = place.x + starts[i] - shift, w = starts[i + 1] - starts[i];
        if (x < place.x - 1 || x + w > place.x + place.w + 1)
            continue; // the next ones come with the key
        const bool active = i == chosen;
        draw_text_in(x, place.y, w, place.h, names[i], 12, active ? color::GREEN : color::TEXT3,
                     active ? Face::BOLD : Face::TEXT);
        if (active)
            fill(x + dp(8), place.y + place.h - dp(3), w - dp(16), dp(3), color::GREEN, 1.5f);
        if (tapped(x, place.y, w, place.h))
            touched = static_cast<int>(i);
    }
    fill(place.x, place.y + place.h, place.w, std::max(dp(1), 1.0f), color::LINE);
    return touched;
}

std::vector<Hint> fitting(std::vector<Hint> hints, float width)
{
    while (hints.size() > 1) {
        float total = dp(8);
        for (const Hint &hint : hints)
            total += dp(17 + 5 + 16) + text_width(hint.text, 10);
        if (total <= width)
            break;
        hints.erase(hints.begin());
    }
    return hints;
}

// --- dates ---

std::string date_text(const std::string &pattern, std::time_t time)
{
    std::tm now = {};
    localtime_r(&time, &now);
    std::string out;
    for (size_t i = 0; i < pattern.size();) {
        const char letter = pattern[i];
        size_t count = 0;
        while (i + count < pattern.size() && pattern[i + count] == letter)
            count++;
        int value = -1;
        switch (letter) {
        case 'y': value = now.tm_year + 1900; break;
        case 'M': value = now.tm_mon + 1; break;
        case 'd': value = now.tm_mday; break;
        case 'H': value = now.tm_hour; break;
        case 'm': value = now.tm_min; break;
        default: break;
        }
        if (value < 0) {
            out += letter;
            i++;
            continue;
        }
        std::string number = std::to_string(value);
        if (number.size() < count)
            number.insert(0, count - number.size(), '0');
        out += number;
        i += count;
    }
    return out;
}

// --- LongList ---

void LongList::to_start()
{
    first_ = 0;
    shift_ = moved_ = pages_ = 0;
    show_to_ = -1;
}

void LongList::show(int from, int to)
{
    show_from_ = from;
    show_to_ = to;
}

void LongList::draw(const Box &place, int count, const std::function<float(int)> &height,
                    const std::function<void(int, const Box &)> &draw_row)
{
    if (count <= 0 || place.h <= 0) {
        to_start();
        return;
    }
    if (first_ >= count) {
        first_ = count - 1;
        shift_ = 0;
    }

    const Pointer &p = pointer();
    const bool inside = p.start_x >= place.x && p.start_x < place.x + place.w && p.start_y >= place.y
        && p.start_y < place.y + place.h;
    if (p.down && p.dragging && inside) {
        moved_ += (dragging_ ? last_y_ : p.start_y) - p.y;
        last_y_ = p.y;
        dragging_ = true;
    } else {
        dragging_ = false;
    }
    shift_ += moved_ + pages_ * place.h * 0.85f;
    moved_ = pages_ = 0;
    while (shift_ < 0 && first_ > 0)
        shift_ += height(--first_);
    shift_ = std::max(shift_, 0.0f);
    for (float h; first_ < count - 1 && shift_ >= (h = height(first_)); first_++)
        shift_ -= h;

    if (show_to_ >= 0 && !dragging_) {
        const int to = std::min(show_to_, count - 1), from = std::clamp(show_from_, 0, to);
        if (from < first_ || (from == first_ && shift_ > 0)) {
            first_ = from;
            shift_ = 0;
        }
        // from the wanted row upwards, no further than the place is high
        float sum = 0;
        int row = to;
        while (row >= first_ && sum < place.h)
            sum += height(row--);
        row++;
        if (sum > place.h && (row > first_ || sum - shift_ > place.h)) {
            first_ = row;
            shift_ = row == to ? 0 : sum - place.h;
        } else if (row > first_) {
            first_ = row;
            shift_ = 0;
        }
    }
    show_to_ = -1;

    // no empty space behind the last row
    float sum = -shift_;
    int row = first_;
    while (row < count && sum < place.h)
        sum += height(row++);
    float missing = row == count ? place.h - sum : 0;
    while (missing > 0 && (shift_ > 0 || first_ > 0)) {
        if (shift_ <= 0)
            shift_ = height(--first_);
        const float step = std::min(shift_, missing);
        shift_ -= step;
        missing -= step;
    }
    shift_ = std::floor(shift_);

    ui_list()->PushClipRect(ImVec2(place.x, place.y), ImVec2(place.x + place.w, place.y + place.h), true);
    float y = place.y - shift_, bottom = 0; // the row at the lower end, with its part
    const int from = first_;
    for (row = first_; row < count && y < place.y + place.h; row++) {
        const float h = height(row);
        draw_row(row, { place.x, y, place.w, h });
        bottom = static_cast<float>(row) + std::min((place.y + place.h - y) / std::max(h, 1.0f), 1.0f);
        y += h;
    }
    ui_list()->PopClipRect();
    visible_ = std::max(row - from, 1);
    if (from > 0 || shift_ > 0 || row < count || y > place.y + place.h + 1) {
        const float top = static_cast<float>(from) + shift_ / std::max(height(from), 1.0f), shown = bottom - top;
        const float bar = std::max(place.h * shown / static_cast<float>(count), dp(24));
        const float at = top / std::max(static_cast<float>(count) - shown, 0.01f);
        fill(place.x + place.w - dp(5), place.y + (place.h - bar) * std::min(at, 1.0f), dp(3), bar,
             faint(color::GREEN, 0.4f), 1.5f);
    }
}

// --- ReadingScreen ---

void ReadingScreen::draw(float width, float height)
{
    const std::vector<Hint> hints = { { "", tr(STR_common_navigate) }, { tr(STR_button_b), tr(STR_common_back) } };
    const Box all = scaffold(width, height, title(), subtitle(), hints, [this] { ui_pop(this); });
    const Box place = head(centered(all, max_dp_));
    list_.draw(place, count(), [&](int row) { return row_height(row, place.w); },
               [&](int row, const Box &box) { draw_row(row, box); });
}

void ReadingScreen::key(int code, bool down)
{
    if (!down)
        return;
    if (code == KEY_UP || code == KEY_DOWN)
        list_.scroll(code == KEY_UP ? -dp(48) : dp(48));
    else if (code == KEY_LEFT || code == KEY_RIGHT)
        list_.scroll_pages(code == KEY_LEFT ? -1 : 1);
    else if (const int direction = key_is_tab(code))
        tab(direction);
    else if (key_is_cancel(code))
        ui_pop(this);
}

// --- numbers to choose ---

namespace {

class SpinDialog : public Screen {
public:
    SpinDialog(std::string title, std::vector<Spin> spins, std::function<void(std::vector<Spin> &)> fix,
               std::function<void(const std::vector<Spin> &)> on_ok)
        : title_(std::move(title)), spins_(std::move(spins)), fix_(std::move(fix)), on_ok_(std::move(on_ok)) { }

    bool is_dialog() const override { return true; }

    void draw(float width, float height) override
    {
        const float gap = dp(8), arrow = dp(34), value = dp(40), head = dp(20 + 14) + line_height(16, Face::TITLE);
        float columns = -gap;
        for (const Spin &spin : spins_)
            columns += dp(spin.width_dp) + gap;
        const float w = std::min(std::max(columns + dp(40), dp(300)), width - dp(16));
        const float h = head + arrow * 2 + value + dp(18 + 42 + 20);
        const float left = (width - w) / 2, top = (height - h) / 2;
        fill(left, top, w, h, color::SURFACE, 17);
        outline(left, top, w, h, color::LINE, 1, 17);
        draw_text(left + dp(20), top + dp(20), title_, 16, color::TEXT, Face::TITLE, w - dp(40));

        float x = left + (w - columns) / 2;
        const float y = top + head;
        for (size_t i = 0; i < spins_.size(); i++) {
            const float wide = dp(spins_[i].width_dp);
            const bool selected = i == selected_;
            draw_symbol(Symbol::UP, x + (wide - dp(24)) / 2, y + dp(5), 24, selected ? color::TEXT : color::TEXT3);
            fill(x, y + arrow, wide, value, color::SURFACE2, 10);
            if (selected)
                outline(x, y + arrow, wide, value, color::RED, 2, 10);
            draw_text_in(x + dp(4), y + arrow, wide - dp(8), value, text_of(spins_[i]), 14, color::GREEN, Face::BOLD);
            draw_symbol(Symbol::DOWN, x + (wide - dp(24)) / 2, y + arrow + value + dp(5), 24,
                        selected ? color::TEXT : color::TEXT3);
            if (tapped(x, y, wide, arrow)) {
                selected_ = i;
                change(1);
            } else if (tapped(x, y + arrow + value, wide, arrow)) {
                selected_ = i;
                change(-1);
            } else if (tapped(x, y + arrow, wide, value)) {
                selected_ = i;
                ui_redraw();
            }
            x += wide + gap;
        }

        const float by = y + arrow * 2 + value + dp(18), wide = (w - dp(50)) / 2;
        button(left + dp(20), by, wide, tr(STR_common_cancel), color::SURFACE2);
        button(left + dp(30) + wide, by, wide, tr(STR_common_ok), color::GREEN);
        if (tapped(left + dp(20), by, wide, dp(42)))
            ui_pop(this);
        else if (tapped(left + dp(30) + wide, by, wide, dp(42)))
            finish();
        else if (!tapped(left, top, w, h) && tapped(0, 0, width, height))
            ui_pop(this);
    }

    void key(int code, bool down) override
    {
        if (!down)
            return;
        if (code == KEY_LEFT && selected_ > 0)
            selected_--;
        else if (code == KEY_RIGHT && selected_ + 1 < spins_.size())
            selected_++;
        else if (code == KEY_UP || code == KEY_DOWN)
            change(code == KEY_UP ? 1 : -1);
        else if (key_is_accept(code))
            finish();
        else if (key_is_cancel(code))
            ui_pop(this);
    }

private:
    std::string title_;
    std::vector<Spin> spins_;
    size_t selected_ = 0;
    std::function<void(std::vector<Spin> &)> fix_;
    std::function<void(const std::vector<Spin> &)> on_ok_;

    static std::string text_of(const Spin &spin)
    {
        const size_t name = static_cast<size_t>(spin.value - spin.low);
        if (name < spin.names.size())
            return spin.names[name];
        std::string text = std::to_string(spin.value);
        while (static_cast<int>(text.size()) < spin.digits)
            text.insert(0, 1, '0');
        return text;
    }

    void change(int step)
    {
        Spin &spin = spins_[selected_];
        spin.value += step;
        if (spin.value > spin.high)
            spin.value = spin.low;
        else if (spin.value < spin.low)
            spin.value = spin.high;
        if (fix_)
            fix_(spins_);
        ui_redraw();
    }

    static void button(float x, float y, float w, const std::string &text, ImU32 color)
    {
        fill(x, y, w, dp(42), color, 12);
        draw_text_in(x + dp(8), y, w - dp(16), dp(42), text, 13, color::WHITE, Face::BOLD);
    }

    void finish()
    {
        std::function<void(const std::vector<Spin> &)> on_ok = std::move(on_ok_);
        const std::vector<Spin> spins = spins_;
        ui_pop(this);
        if (on_ok)
            on_ok(spins);
    }
};

}

void open_spins(const std::string &title, std::vector<Spin> spins, std::function<void(std::vector<Spin> &)> fix,
                std::function<void(const std::vector<Spin> &)> on_ok)
{
    ui_push(std::make_unique<SpinDialog>(title, std::move(spins), std::move(fix), std::move(on_ok)));
}
