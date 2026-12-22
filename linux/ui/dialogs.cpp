// SeedlessDialog and what the app makes of it.
#include <algorithm>

#include "internal.h"

namespace {

// The panel of a dialog in the middle; returns the place inside it.
Box panel(float width, float height, float wide_dp, float content_height)
{
    float w = std::min(dp(wide_dp), width - dp(24)), h = std::min(content_height, height - dp(16));
    float x = (width - w) / 2, y = (height - h) / 2;
    fill(x, y, w, h, color::SURFACE, 17);
    outline(x, y, w, h, color::LINE, 1, 17);
    return { x, y, w, h };
}

class ConfirmDialog : public Screen {
public:
    ConfirmDialog(std::string title, std::string text, std::string yes, bool danger, std::function<void()> on_yes)
        : title_(std::move(title)), text_(std::move(text)), yes_(std::move(yes)), danger_(danger),
          on_yes_(std::move(on_yes)) { }

    bool is_dialog() const override { return true; }

    void draw(float width, float height) override
    {
        const float room = std::min(dp(330), width - dp(24)) - dp(44);
        float h = dp(22 + 34 + 12) + draw_paragraph(0, 0, room, title_, 17, 0, Face::TITLE) + dp(8)
            + draw_paragraph(0, 0, room, text_, 12.5f, 0) + dp(20 + 42 + 22);
        Box box = panel(width, height, 330, h);
        float x = box.x + dp(22), y = box.y + dp(22);
        draw_icon(Icon::WARNING, box.x + (box.w - dp(34)) / 2, y, 34, danger_ ? color::RED : color::GREEN);
        y += dp(34 + 12);
        y += draw_paragraph(x, y, room, title_, 17, color::TEXT, Face::TITLE, 0.5f) + dp(8);
        y += draw_paragraph(x, y, room, text_, 12.5f, color::TEXT3, Face::TEXT, 0.5f) + dp(20);
        const float wide = (room - dp(10)) / 2;
        button(x, y, wide, tr(STR_common_cancel), color::SURFACE2, !yes_selected_);
        button(x + wide + dp(10), y, wide, yes_, danger_ ? color::RED : color::GREEN, yes_selected_);
        if (tapped(x, y, wide, dp(42)))
            finish(false);
        else if (tapped(x + wide + dp(10), y, wide, dp(42)))
            finish(true);
        else if (!tapped(box.x, box.y, box.w, box.h) && tapped(0, 0, width, height))
            finish(false);
    }

    void key(int code, bool down) override
    {
        if (!down)
            return;
        if (code == KEY_LEFT || code == KEY_RIGHT)
            yes_selected_ = code == KEY_RIGHT;
        else if (key_is_cancel(code))
            finish(false);
        else if (key_is_accept(code))
            finish(yes_selected_);
    }

private:
    std::string title_, text_, yes_;
    bool danger_, yes_selected_ = false;
    std::function<void()> on_yes_;

    static void button(float x, float y, float w, const std::string &text, ImU32 color, bool selected)
    {
        fill(x, y, w, dp(42), color, 12);
        if (selected)
            outline(x, y, w, dp(42), color::TEXT, 2, 12);
        draw_text_in(x + dp(8), y, w - dp(16), dp(42), text, 13, color::WHITE, Face::BOLD);
    }

    void finish(bool yes)
    {
        std::function<void()> on_yes = std::move(on_yes_);
        ui_pop(this);
        if (yes && on_yes)
            on_yes();
    }
};

class ChoiceDialog : public Screen {
public:
    ChoiceDialog(std::string title, std::vector<std::string> options, int selected, std::function<void(int)> on_choice)
        : title_(std::move(title)), options_(std::move(options)), chosen_(selected), on_choice_(std::move(on_choice))
    {
        cursor_.set_items(static_cast<int>(options_.size()));
        cursor_.index = std::clamp(selected, 0, std::max(cursor_.count() - 1, 0));
    }

    bool is_dialog() const override { return true; }

    void draw(float width, float height) override
    {
        const float head = dp(20 + 12) + line_height(16, Face::TITLE), foot = dp(14), row = dp(42 + 4);
        const float rows = row * static_cast<float>(options_.size());
        Box box = panel(width, height, 360, head + rows + foot);
        draw_text(box.x + dp(20), box.y + dp(20), title_, 16, color::TEXT, Face::TITLE, box.w - dp(40));

        const float x = box.x + dp(12), w = box.w - dp(24), top = box.y + head, room = box.h - head - foot;
        if (follow_) {
            float at = row * static_cast<float>(cursor_.index);
            scroll_.show(at, at + row);
            follow_ = false;
        }
        int touched = -1;
        scroll_.begin(box.x, top, box.w, room, rows);
        for (size_t i = 0; i < options_.size(); i++) {
            const bool chosen = static_cast<int>(i) == chosen_;
            float y = top + row * static_cast<float>(i) - scroll_.offset + dp(2), h = dp(42);
            fill(x, y, w, h, chosen ? color::GREEN_DIM : color::SURFACE2, 12);
            if (static_cast<int>(i) == cursor_.index)
                outline(x, y, w, h, color::RED, 2, 12);
            const ImVec2 dot(x + dp(12 + 8), y + h / 2);
            ui_list()->AddCircle(dot, dp(7), chosen ? color::GREEN : color::TEXT3, 0, dp(2));
            if (chosen)
                ui_list()->AddCircleFilled(dot, dp(4), color::GREEN);
            draw_text_in(x + dp(38), y, w - dp(50), h, options_[i], 13.5f, color::TEXT,
                         chosen ? Face::BOLD : Face::TEXT, 0);
            if (tapped(x, y, w, h))
                touched = static_cast<int>(i);
        }
        scroll_.end();
        if (touched >= 0)
            finish(touched);
        else if (!tapped(box.x, box.y, box.w, box.h) && tapped(0, 0, width, height))
            ui_pop(this);
    }

    void key(int code, bool down) override
    {
        if (!down)
            return;
        switch (cursor_.key(code)) {
        case MenuCursor::MOVED: follow_ = true; break;
        case MenuCursor::ACCEPT: finish(cursor_.index); break;
        case MenuCursor::CANCEL: ui_pop(this); break;
        default: break;
        }
    }

private:
    std::string title_;
    std::vector<std::string> options_;
    int chosen_;
    std::function<void(int)> on_choice_;
    MenuCursor cursor_;
    Scroll scroll_;
    bool follow_ = true;

    void finish(int index)
    {
        std::function<void(int)> on_choice = std::move(on_choice_);
        ui_pop(this);
        if (on_choice)
            on_choice(index);
    }
};

}

void ui_confirm(const std::string &title, const std::string &text, const std::string &yes, bool danger,
                std::function<void()> on_yes)
{
    ui_push(std::make_unique<ConfirmDialog>(title, text, yes, danger, std::move(on_yes)));
}

void ui_choice(const std::string &title, const std::vector<std::string> &options, int selected,
               std::function<void(int)> on_choice)
{
    ui_push(std::make_unique<ChoiceDialog>(title, options, selected, std::move(on_choice)));
}
