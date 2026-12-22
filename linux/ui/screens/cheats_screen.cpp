// The cheats of the database and the user's own: CheatsScreen of the app.
#include <algorithm>

#include "app_api.h"
#include "cheat_list.h"
#include "parts.h"
#include "screens.h"

namespace {

constexpr float SIDE = 16, PAD = 14;
constexpr int NAME_UNITS = 80;      // so that the line fits the core's 256 bytes
constexpr int CODE_UNITS = 900;     // and this the keyboard's buffer

// A new cheat or one that is there: only its switch can change then.
class CheatEditor : public Screen {
public:
    CheatEditor(int index, std::function<void()> on_done) : index_(index), on_done_(std::move(on_done))
    {
        nds_t *core = app_core();
        if (index_ >= 0) {
            uint32_t words = 0;
            const int32_t *codes = nds_cheat_custom_data(core, index_, &words);
            lines_ = cheat_lines(codes, words);
            name_ = cheat_text(nds_cheat_custom_name(core, index_));
            enabled_ = nds_cheat_custom_enabled(core, index_) != 0;
        }
        build();
        if (index_ >= 0)
            rows_.select(static_cast<int>(lines_.size()) + 1);
    }

    void draw(float width, float height) override
    {
        const bool fresh = index_ < 0;
        const std::vector<Hint> hints = { { "", tr(STR_common_navigate) }, { tr(STR_button_a), tr(STR_common_change) },
                                          { tr(STR_button_b), tr(STR_common_back) } };
        const Box place = scaffold(width, height, tr(fresh ? STR_cheats_add_cheat : STR_cheats_edit_cheat),
                                   fresh ? tr(STR_cheats_new_custom_code)
                                       : name_.empty() ? tr(STR_cheats_custom_cheat) : name_,
                                   hints, [this] { ui_pop(this); });
        rows_.draw(centered(place, 680));
    }

    void key(int code, bool down) override
    {
        if (down && rows_.key(code) == MenuCursor::CANCEL)
            ui_pop(this);
    }

private:
    const int index_;
    std::function<void()> on_done_;
    std::string name_, error_;
    std::vector<std::string> lines_;
    bool enabled_ = false;
    RowList rows_;

    void done()
    {
        const std::function<void()> on_done = on_done_;
        ui_pop(this);
        on_done();
    }

    void replace(size_t number, const std::string &text)
    {
        const std::vector<std::string> more = split_cheat(text);
        if (number < lines_.size())
            lines_.erase(lines_.begin() + static_cast<std::ptrdiff_t>(number));
        lines_.insert(lines_.begin() + static_cast<std::ptrdiff_t>(number), more.begin(), more.end());
        const int row = rows_.selected();
        error_.clear();
        build();
        // stays behind what was added, for the next one
        if (number + more.size() >= lines_.size() && !more.empty())
            rows_.select(static_cast<int>(lines_.size()) + 1);
        else
            rows_.select(row);
        ui_redraw();
    }

    void save()
    {
        nds_t *core = app_core();
        if (index_ >= 0) {
            nds_cheat_set_custom_enabled(core, index_, enabled_);
            done();
            return;
        }
        std::string text;
        for (const std::string &line : lines_)
            text += line + "\n";
        const std::optional<std::vector<int32_t>> codes = parse_cheat(text);
        if (!codes) {
            fail(STR_cheats_invalid_code_format_8_hex_digit_pairs);
            return;
        }
        const uint32_t words = static_cast<uint32_t>(codes->size());
        if (nds_cheat_find_custom(core, codes->data(), words) >= 0) {
            fail(STR_cheats_that_cheat_already_exists);
            return;
        }
        const int result = nds_cheat_add_custom(core, name_.c_str(), codes->data(), words, enabled_);
        if (result != NDS_CHEAT_ADD_FAILED)
            cheats_repair_custom(core);
        if (result == NDS_CHEAT_ADDED)
            done();
        else
            fail(result == NDS_CHEAT_ADD_FAILED ? STR_cheats_couldn_t_add_the_cheat : STR_cheats_couldn_t_save_the_cheat);
    }

    void fail(string_id_t text)
    {
        error_ = tr(text);
        const int row = rows_.selected();
        build();
        rows_.select(row);
        ui_redraw();
    }

    void build()
    {
        const bool fresh = index_ < 0;
        rows_.clear();
        rows_.header(tr(STR_cheats_cheat_details));
        rows_.entry(tr(STR_common_name), "", name_, NAME_UNITS, false, [this](const std::string &name) {
            name_ = name;
            build();
        });
        if (!fresh)
            rows_.disable();
        // The app has one field of many lines. A line is a row here, so that a
        // pad and the keyboard for one line can change it.
        if (!fresh)
            rows_.header(tr(STR_cheats_code_xxxxxxxx_yyyyyyyy));
        for (size_t i = 0; i < lines_.size(); i++) {
            rows_.entry(std::to_string(i + 1), "", lines_[i], CODE_UNITS, false,
                        [this, i](const std::string &text) { replace(i, text); });
            if (!fresh)
                rows_.disable();
        }
        if (fresh)
            rows_.entry(tr(STR_cheats_code_xxxxxxxx_yyyyyyyy), "", "", CODE_UNITS, false,
                        [this](const std::string &text) { replace(lines_.size(), text); });

        rows_.header(tr(STR_common_status));
        rows_.toggle(tr(STR_cheats_enable_cheat), tr(STR_cheats_apply_this_code_to_the_game), enabled_, [this](bool on) {
            enabled_ = on;
            build();
        });
        if (!error_.empty())
            rows_.custom(34, [this](const Box &box, bool) {
                draw_text_in(box.x + dp(4), box.y, box.w - dp(8), box.h, error_, 13, color::RED, Face::BOLD, 0, 0.7f);
            }, nullptr);
        rows_.nav(tr(STR_common_save), "", [this] { save(); });
        if (!fresh)
            rows_.nav(tr(STR_common_delete), "", [this] {
                nds_cheat_remove_custom(app_core(), index_);
                cheats_repair_custom(app_core());
                done();
            });
    }
};

class CheatsScreen : public Screen {
public:
    CheatsScreen() { read(); }

    // The app has the core read the record again after it is written, while the
    // next screen may still use its names. Writing it makes the list of active
    // cheats anew already, so there is no need to. The program may also end
    // while the screen is open.
    ~CheatsScreen() override
    {
        if (changed_)
            nds_cheat_update(app_core(), 0);
    }

    void draw(float width, float height) override
    {
        nds_t *core = app_core();
        const CheatRow *current = selected();
        std::vector<Hint> hints = { { "", tr(STR_common_navigate) } };
        if (current != nullptr && current->kind == CheatRow::DATABASE) {
            hints.push_back({ tr(STR_button_a), tr(STR_cheats_toggle) });
        } else if (current != nullptr) {
            hints.push_back({ tr(STR_button_a), tr(current->kind == CheatRow::ADD ? STR_cheats_add_cheat
                                                                                 : STR_cheats_edit_cheat) });
            if (current->kind == CheatRow::CUSTOM)
                hints.push_back({ tr(STR_button_y), tr(STR_cheats_toggle) });
        }
        hints.push_back({ tr(STR_button_b), tr(STR_common_back) });
        const Box all = scaffold(width, height, tr(STR_common_cheats),
                                 active_ > 0 ? trf(STR_common_active, active_) : tr(STR_cheats_none_active),
                                 fitting(hints, width), [this] { ui_pop(this); });
        const Box place = centered(all, 760);
        const int touched_tab = draw_segments({ place.x + dp(SIDE), place.y + dp(8), place.w - dp(SIDE * 2), dp(34) },
                                              { upper_case(tr(STR_cheats_database)), upper_case(tr(STR_cheats_custom)) },
                                              tab_);
        const float foot = line_height(9.5f) + dp(8);
        const Box middle = { place.x, place.y + dp(48), place.w, place.h - dp(48) - foot };
        draw_text(place.x + dp(18), place.y + place.h - foot + dp(2), tr(STR_cheats_cheats_apply_when_you_resume), 9.5f,
                  color::TEXT3, Face::TEXT, place.w - dp(36), 0.8f);

        const bool own = tab_ == 1;
        if (rows_.size() <= (own ? 1u : 0u)) {
            const std::string text = tr(own ? STR_cheats_add_your_own_cheats_with_the_button
                                            : STR_cheats_no_cheats_in_the_database_for_this_game);
            const float room = middle.w - dp(64), high = draw_paragraph(0, 0, room, text, 13, 0);
            const float top = middle.y + std::max((middle.h - high) / 2, own ? dp(64) : 0.0f);
            if (top + high <= middle.y + middle.h)
                draw_paragraph(middle.x + dp(32), top, room, text, 13, color::TEXT3, Face::TEXT, 0.5f);
        }

        if (follow_ && !stops_.empty()) {
            const int row = stops_[static_cast<size_t>(cursor_.index)];
            // with the name of its folder, when that is right above it
            list_.show(row > 0 && rows_[static_cast<size_t>(row) - 1].is_header() ? row - 1 : row, row);
        }
        follow_ = false;
        int touched = -1;
        bool on_switch = false;
        list_.draw(middle, static_cast<int>(rows_.size()),
                   [&](int row) { return row_height(core, rows_[static_cast<size_t>(row)], middle.w); },
                   [&](int row, const Box &box) {
                       const CheatRow &cheat = rows_[static_cast<size_t>(row)];
                       draw_row(core, cheat, box, current == &cheat);
                       if (cheat.is_header())
                           return;
                       if (tapped(box.x + box.w - dp(SIDE + PAD + 50), box.y, dp(SIDE + PAD + 50), box.h)) {
                           touched = row;
                           on_switch = true;
                       } else if (tapped(box.x, box.y, box.w, box.h)) {
                           touched = row;
                       }
                   });
        if (touched_tab >= 0) {
            choose_tab(touched_tab);
        } else if (touched >= 0) {
            cursor_.index = static_cast<int>(std::lower_bound(stops_.begin(), stops_.end(), touched) - stops_.begin());
            const CheatRow &cheat = rows_[static_cast<size_t>(touched)];
            if (on_switch && cheat.kind == CheatRow::CUSTOM)
                switch_custom(cheat.index);
            else
                accept(cheat);
        }
    }

    void key(int code, bool down) override
    {
        if (!down)
            return;
        const CheatRow *current = selected();
        const int page = std::max(list_.visible() - 1, 1);
        if (code == KEY_LEFT || code == KEY_RIGHT) {
            cursor_.index = std::clamp(cursor_.index + (code == KEY_LEFT ? -page : page), 0,
                                       std::max(static_cast<int>(stops_.size()) - 1, 0));
            follow_ = true;
            return;
        }
        if (code == KEY_Y) {
            if (current != nullptr && current->kind == CheatRow::CUSTOM)
                switch_custom(current->index);
            return;
        }
        cursor_.set_items(static_cast<int>(stops_.size()));
        switch (cursor_.key(code)) {
        case MenuCursor::MOVED: follow_ = true; break;
        case MenuCursor::ACCEPT:
            if (current != nullptr)
                accept(*current);
            break;
        case MenuCursor::CANCEL: ui_pop(this); break;
        case MenuCursor::TAB_BACK: choose_tab(0); break;
        case MenuCursor::TAB_ON: choose_tab(1); break;
        default: break;
        }
    }

private:
    int tab_ = 0;
    std::vector<CheatRow> rows_;
    std::vector<int> stops_;        // the rows that are no headers
    MenuCursor cursor_;
    LongList list_;
    int active_ = 0;
    bool follow_ = true, changed_ = false;

    void read()
    {
        nds_t *core = app_core();
        rows_ = tab_ == 0 ? cheat_database_rows(core) : cheat_custom_rows(core);
        stops_.clear();
        for (size_t i = 0; i < rows_.size(); i++)
            if (!rows_[i].is_header())
                stops_.push_back(static_cast<int>(i));
        cursor_.set_items(static_cast<int>(stops_.size()));
        active_ = cheats_active(core);
        follow_ = true;
        ui_redraw();
    }

    const CheatRow *selected() const
    {
        const size_t index = static_cast<size_t>(cursor_.index);
        return index < stops_.size() ? &rows_[static_cast<size_t>(stops_[index])] : nullptr;
    }

    void choose_tab(int tab)
    {
        if (tab == tab_)
            return;
        tab_ = tab;
        cursor_.index = 0;
        list_.to_start();
        read();
    }

    void accept(const CheatRow &cheat)
    {
        if (cheat.kind == CheatRow::DATABASE) {
            nds_t *core = app_core();
            cheat_switch(core, cheat.index, !nds_cheat_enabled(core, cheat.index));
            active_ = cheats_active(core);
            changed_ = true;
            ui_redraw();
        } else {
            ui_push(std::make_unique<CheatEditor>(cheat.index, [this] { read(); }));
        }
    }

    void switch_custom(int index)
    {
        nds_t *core = app_core();
        nds_cheat_set_custom_enabled(core, index, !nds_cheat_custom_enabled(core, index));
        active_ = cheats_active(core);
        ui_redraw();
    }


    // --- rows ---

    static float text_room(const CheatRow &cheat, float width)
    {
        return width - dp(SIDE * 2 + PAD * 2 + 44 + 12) - (cheat.kind == CheatRow::CUSTOM ? dp(38 + 12) : 0);
    }

    static std::string name_of(nds_t *core, const CheatRow &cheat)
    {
        if (cheat.kind == CheatRow::DATABASE)
            return cheat_text(nds_cheat_name(core, cheat.index));
        const std::string name = cheat_text(nds_cheat_custom_name(core, cheat.index));
        return name.empty() ? tr(STR_cheats_unnamed_cheat) : name;
    }

    static float row_height(nds_t *core, const CheatRow &cheat, float width)
    {
        if (cheat.is_header())
            return dp(18 + 6) + line_height(10.5f, Face::BOLD);
        if (cheat.kind == CheatRow::ADD)
            return dp(54 + 6);
        const float room = text_room(cheat, width);
        float text = draw_paragraph(0, 0, room, name_of(core, cheat), 13.5f, 0);
        if (cheat.kind == CheatRow::CUSTOM)
            return std::max(text + line_height(10), dp(38)) + dp(8 * 2 + 6);
        const std::string note = cheat_text(nds_cheat_note(core, cheat.index));
        if (!note.empty())
            text += dp(1) + draw_paragraph(0, 0, room, note, 11, 0);
        return std::max(text, dp(26)) + dp(10 * 2 + 4);
    }

    static void draw_header(nds_t *core, const CheatRow &cheat, const Box &box)
    {
        const bool folder = cheat.kind == CheatRow::FOLDER;
        const std::string name = folder ? cheat_text(nds_cheat_folder_name(core, cheat.index)) : tr(STR_cheats_other);
        const float y = box.y + dp(18), size = 10.5f, high = line_height(size, Face::BOLD);
        draw_icon(Icon::FOLDER, box.x + dp(18), y + (high - dp(14)) / 2, 14, color::GREEN);
        float x = box.x + dp(18 + 14 + 6), room = box.x + box.w - dp(18) - x;
        std::string only;
        if (folder && !nds_cheat_folder_multi_select(core, cheat.index)) {
            only = upper_case(trf(STR_detail_suffix, tr(STR_cheats_only_one)));
            room -= text_width(only, 9, Face::BOLD);
        }
        x += draw_text(x, y, upper_case(name), size, color::TEXT3, Face::BOLD, room);
        if (!only.empty())
            draw_text(x, y + (high - line_height(9, Face::BOLD)) / 2, only, 9, color::RED, Face::BOLD);
    }

    static void draw_row(nds_t *core, const CheatRow &cheat, const Box &place, bool selected)
    {
        if (cheat.is_header()) {
            draw_header(core, cheat, place);
            return;
        }
        const float between = cheat.kind == CheatRow::DATABASE ? 2 : 3;
        const Box box = { place.x + dp(SIDE), place.y + dp(between), place.w - dp(SIDE * 2), place.h - dp(between * 2) };
        fill(box.x, box.y, box.w, box.h, color::SURFACE, 12);
        if (selected)
            outline(box.x, box.y, box.w, box.h, color::RED, 2, 12);
        float x = box.x + dp(PAD);
        if (cheat.kind != CheatRow::DATABASE) {
            draw_badge(cheat.kind == CheatRow::ADD ? Picture(Icon::ADD) : Picture(Symbol::CODE), x,
                       box.y + (box.h - dp(38)) / 2, 38, color::GREEN);
            x += dp(38 + 12);
        }
        if (cheat.kind == CheatRow::ADD) {
            draw_text_in(x, box.y, box.x + box.w - dp(PAD) - x, box.h, tr(STR_cheats_add_cheat), 13.5f, color::TEXT,
                         Face::TEXT, 0);
            return;
        }
        const float room = text_room(cheat, place.w);
        const std::string name = name_of(core, cheat);
        const float name_h = draw_paragraph(0, 0, room, name, 13.5f, 0);
        if (cheat.kind == CheatRow::CUSTOM) {
            uint32_t words = 0;
            nds_cheat_custom_data(core, cheat.index, &words);
            const int lines = static_cast<int>(words / 2);
            const float y = box.y + (box.h - name_h - line_height(10)) / 2;
            draw_paragraph(x, y, room, name, 13.5f, color::TEXT);
            draw_text(x, y + name_h, trn(PLURAL_cheats_lines_of_code, lines, lines), 10, color::TEXT3, Face::TEXT, room);
            draw_switch(box.x + box.w - dp(PAD), box.y + box.h / 2, nds_cheat_custom_enabled(core, cheat.index) != 0);
            return;
        }
        const std::string note = cheat_text(nds_cheat_note(core, cheat.index));
        const float note_h = note.empty() ? 0 : dp(1) + draw_paragraph(0, 0, room, note, 11, 0);
        const float y = box.y + (box.h - name_h - note_h) / 2;
        draw_paragraph(x, y, room, name, 13.5f, color::TEXT);
        if (!note.empty())
            draw_paragraph(x, y + name_h + dp(1), room, note, 11, color::TEXT3);
        draw_switch(box.x + box.w - dp(PAD), box.y + box.h / 2, nds_cheat_enabled(core, cheat.index) != 0);
    }
};

}

ScreenPtr make_cheats_screen() { return std::make_unique<CheatsScreen>(); }
