// Save state and Load state: StateMenu of the app.
#include <algorithm>
#include <array>
#include <cstdio>
#include <vector>

#include <sys/stat.h>

#include "app_api.h"
#include "parts.h"
#include "screens.h"

namespace {

constexpr int WIDTH = 256, HEIGHT = 192;
constexpr int LAST_SLOT = STATE_SLOTS - 1;      // the app calls it the quick one
constexpr Uint32 REREAD_MS = 400;
constexpr int REREADS = 25;
constexpr float THUMB_W = 84, THUMB_H = 63, INNER = 12, GAP = 8;

struct Slot {
    bool there = false;
    time_t time = 0;
    long nanoseconds = 0;
    long long size = 0;
    bool looked = false;            // for a picture
    ImTextureID picture = ImTextureID_Invalid;
};

std::string label(int slot) { return slot == LAST_SLOT ? tr(STR_state_slot_10) : trf(STR_state_slot, slot + 1); }

class StateScreen : public Screen {
public:
    explicit StateScreen(bool load) : load_(load) { read(); }
    ~StateScreen() override
    {
        for (Slot &slot : slots_)
            forget(slot);
    }

    void draw(float width, float height) override
    {
        if (reread_left_ > 0 && static_cast<Sint32>(SDL_GetTicks() - reread_at_) >= 0)
            reread();

        columns_ = width > height && width >= dp(440) ? 2 : 1;
        cursor_.set_items(STATE_SLOTS, columns_);
        std::vector<Hint> hints = { { "", tr(STR_common_navigate) },
                                    { tr(STR_button_a), tr(load_ ? STR_state_load : STR_common_save) } };
        if (slots_[static_cast<size_t>(cursor_.index)].there)
            hints.push_back({ tr(STR_button_y), tr(STR_common_delete) });
        hints.push_back({ tr(STR_button_b), tr(STR_common_cancel) });
        const Box all = scaffold(width, height, tr(load_ ? STR_common_load_state : STR_common_save_state),
                                 tr(load_ ? STR_state_pick_a_state : STR_state_pick_a_slot), fitting(hints, width),
                                 [this] { ui_pop(this); });
        const Box place = centered(all, 760);
        const float x = place.x + dp(16), w = place.w - dp(32), gap = dp(GAP);
        const float card = (w - gap * static_cast<float>(columns_ - 1)) / static_cast<float>(columns_);
        const float high = dp(THUMB_H + INNER * 2), step = high + gap;
        const int rows = (STATE_SLOTS + columns_ - 1) / columns_;
        const float content = dp(32) + step * static_cast<float>(rows) - gap;
        if (follow_) {
            const int row = cursor_.index / columns_;
            const float top = dp(16) + step * static_cast<float>(row);
            scroll_.show(row == 0 ? 0 : top - gap, row == rows - 1 ? content : top + high + gap);
            follow_ = false;
        }

        int touched = -1, trash = -1;
        bool looked = false;
        scroll_.begin(place.x, place.y, place.w, place.h, content);
        for (int i = 0; i < STATE_SLOTS; i++) {
            Slot &slot = slots_[static_cast<size_t>(i)];
            const Box box = { x + (card + gap) * static_cast<float>(i % columns_),
                              place.y - scroll_.offset + dp(16) + step * static_cast<float>(i / columns_), card, high };
            if (box.y + box.h < place.y || box.y > place.y + place.h)
                continue;
            // one picture for each frame: a state is large, and the list is
            // there at once
            if (slot.there && !slot.looked && !looked) {
                look(i);
                looked = true;
            } else if (slot.there && !slot.looked) {
                ui_redraw();
            }
            draw_slot(i, box);
            if (slot.there && app_has_touch() && tapped(box.x + box.w - dp(48), box.y, dp(48), box.h))
                trash = i;
            else if ((slot.there || !load_) && tapped(box.x, box.y, box.w, box.h))
                touched = i;
        }
        scroll_.end();
        if (touched >= 0)
            cursor_.index = touched;
        if (touched >= 0)
            use(touched);
        else if (trash >= 0)
            ask_delete(trash);
    }

    void key(int code, bool down) override
    {
        if (!down)
            return;
        if (code == KEY_Y || code == KEY_DELETE) {
            if (slots_[static_cast<size_t>(cursor_.index)].there)
                ask_delete(cursor_.index);
            return;
        }
        cursor_.set_items(STATE_SLOTS, columns_);
        switch (cursor_.key(code)) {
        case MenuCursor::MOVED: follow_ = true; break;
        case MenuCursor::ACCEPT: use(cursor_.index); break;
        case MenuCursor::CANCEL: ui_pop(this); break;
        default: break;
        }
    }

    int next_ms() override
    {
        if (reread_left_ <= 0)
            return -1;
        return std::max(static_cast<int>(static_cast<Sint32>(reread_at_ - SDL_GetTicks())), 0);
    }

private:
    const bool load_;
    std::array<Slot, STATE_SLOTS> slots_;
    MenuCursor cursor_;
    Scroll scroll_;
    int columns_ = 1;
    bool follow_ = true;

    // The core writes a state a little later: look for it until it is there
    // and does not change any more.
    int reread_left_ = 0, reread_slot_ = 0;
    bool written_ = false;
    Uint32 reread_at_ = 0;

    static void forget(Slot &slot)
    {
        if (slot.picture != ImTextureID_Invalid)
            texture_free(slot.picture);
        slot = Slot();
    }

    // Returns whether the slot has another state than before.
    bool read_slot(int number)
    {
        Slot &slot = slots_[static_cast<size_t>(number)];
        char path[PATH_MAX];
        struct stat info = {};
        const bool there = app_state_path(number, path, sizeof path) == 0 && stat(path, &info) == 0
            && S_ISREG(info.st_mode);
        if (there == slot.there
            && (!there || (info.st_mtim.tv_sec == slot.time && info.st_mtim.tv_nsec == slot.nanoseconds
                           && info.st_size == slot.size)))
            return false;
        forget(slot);
        if (there) {
            slot.there = true;
            slot.time = info.st_mtim.tv_sec;
            slot.nanoseconds = info.st_mtim.tv_nsec;
            slot.size = info.st_size;
        }
        return true;
    }

    void read()
    {
        for (int i = 0; i < STATE_SLOTS; i++)
            read_slot(i);
    }

    void reread()
    {
        const bool changed = read_slot(reread_slot_);
        if (written_ && !changed) {
            reread_left_ = 0;
            return;
        }
        written_ = written_ || changed;
        reread_left_--;
        reread_at_ = SDL_GetTicks() + REREAD_MS;
    }

    // SeedlessCore.snapshotFile(): the picture of the upper screen in a state.
    void look(int number)
    {
        Slot &slot = slots_[static_cast<size_t>(number)];
        slot.looked = true;
        std::vector<uint16_t> top(WIDTH * HEIGHT), bottom(WIDTH * HEIGHT);
        const std::string name = "User/savestates/" + std::string(app_game()) + "_" + std::to_string(number) + ".dss";
        const int result = nds_snapshot_file(app_core(), name.c_str(), top.data(), bottom.data());
        if (result != 0 && result != -2)
            return;
        std::vector<uint8_t> pixels(WIDTH * HEIGHT * 4);
        for (size_t i = 0; i < top.size(); i++) {
            const uint16_t p = top[i];
            pixels[i * 4] = static_cast<uint8_t>((p & 31) << 3);
            pixels[i * 4 + 1] = static_cast<uint8_t>(p >> 3 & 0xfc);
            pixels[i * 4 + 2] = static_cast<uint8_t>(p >> 8 & 0xf8);
            pixels[i * 4 + 3] = 255;
        }
        slot.picture = texture_rgba(WIDTH, HEIGHT, pixels.data(), true);
    }

    void draw_slot(int number, const Box &box) const
    {
        const Slot &slot = slots_[static_cast<size_t>(number)];
        const bool quick = number == LAST_SLOT, selected = number == cursor_.index;
        const float strength = load_ && !slot.there ? 0.45f : 1;
        fill(box.x, box.y, box.w, box.h, color::SURFACE, 14);
        outline(box.x, box.y, box.w, box.h, selected ? color::RED : quick ? faint(color::RED, 0.45f) : color::LINE,
                selected ? 2 : 1, 14);
        const float x = box.x + dp(INNER), y = box.y + dp(INNER);
        if (slot.picture != ImTextureID_Invalid) {
            draw_image(slot.picture, x, y, dp(THUMB_W), dp(THUMB_H), 11);
        } else {
            fill(x, y, dp(THUMB_W), dp(THUMB_H), faint(color::SURFACE2, strength), 11);
            draw_picture(quick ? Picture(Icon::BOLT) : load_ ? Picture(Symbol::DOWNLOAD) : Picture(Icon::SAVE),
                         x + dp(THUMB_W - 24) / 2, y + dp(THUMB_H - 24) / 2, 24, faint(color::TEXT3, strength));
        }

        const bool trash = slot.there && app_has_touch();
        const float left = x + dp(THUMB_W + 12), room = box.x + box.w - dp(INNER) - left - (trash ? dp(36) : 0);
        const std::string text = slot.there
            ? trf(STR_state_kb_2, date_text(tr(STR_state_dd_mm_yyyy_hh_mm), slot.time), slot.size / 1024)
            : tr(load_ ? STR_common_empty : STR_state_empty_press_to_save);
        const float title = line_height(14, Face::TITLE), below = draw_paragraph(0, 0, room, text, 10, 0);
        const float top = box.y + (box.h - title - dp(3) - below) / 2;
        const float wide = draw_text(left, top, label(number), 14, faint(color::TEXT, strength), Face::TITLE, room, 0.8f);
        const std::string more = tr(STR_common_quick);
        if (quick && wide + text_width(more, 8.5f, Face::BOLD) <= room)
            draw_text(left + wide, top + title - line_height(8.5f, Face::BOLD) - dp(2), more, 8.5f,
                      faint(color::RED, strength), Face::BOLD);
        draw_paragraph(left, top + title + dp(3), room, text, 10, faint(color::TEXT3, strength));
        if (trash)
            draw_symbol(Symbol::TRASH, box.x + box.w - dp(INNER + 25), box.y + (box.h - dp(17)) / 2, 17, color::RED);
    }

    void use(int number)
    {
        const Slot &slot = slots_[static_cast<size_t>(number)];
        if (load_) {
            if (!slot.there)
                return;
            if (app_state_load(number))
                ui_close_all();
            else
                ui_message(trf(STR_state_empty_or_corrupt_slot, label(number)));
            return;
        }
        if (!app_state_save(number)) {
            ui_message(trf(STR_state_could_not_save_to, label(number)));
            return;
        }
        ui_message(trf(STR_state_saved_to, label(number)));
        reread_slot_ = number;
        reread_left_ = REREADS;
        reread_at_ = SDL_GetTicks() + REREAD_MS;
        written_ = false;
    }

    void ask_delete(int number)
    {
        cursor_.index = number;
        ui_confirm(trf(STR_common_delete_2, label(number)), tr(STR_state_this_permanently_deletes_the_savestate_in),
                   tr(STR_common_delete), true, [this, number] {
                       app_state_delete(number);
                       read_slot(number);
                       if (!slots_[static_cast<size_t>(number)].there)
                           ui_message(trf(STR_state_deleted, label(number)));
                       ui_redraw();
                   });
    }
};

}

ScreenPtr make_state_screen(bool load) { return std::make_unique<StateScreen>(load); }
