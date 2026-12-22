// AchievementsScreen and LeaderboardsScreen of the app.
#include <algorithm>
#include <cmath>

#include "draw.h"
#include "parts.h"
#include "session.h"

namespace ra {
namespace {

constexpr float LIST_WIDTH = 760, ENTRIES_WIDTH = 640;
constexpr float ROW_SIDE = 18, ROW_GAP = 5; // of RowList

// The part in the middle of `place` that a list gets.
Box middle(const Box &place, float most_dp)
{
    const float w = std::min(place.w, dp(most_dp));
    return { place.x + (place.w - w) / 2, place.y, w, place.h };
}

void draw_empty(const Box &place, const std::string &text)
{
    const float room = std::min(place.w - dp(64), dp(420));
    const float tall = draw_paragraph(0, 0, room, text, 13, 0);
    draw_paragraph(place.x + (place.w - room) / 2, place.y + (place.h - tall) / 2, room, text, 13, color::TEXT3,
                   Face::TEXT, 0.5f);
}

std::string bucket_name(const Bucket &bucket)
{
    static constexpr string_id_t names[] = {
        STR_ra_locked, STR_ra_unlocked, STR_ra_unsupported, STR_ra_unofficial, STR_ra_recently_unlocked,
        STR_ra_active_challenges, STR_ra_almost_there, STR_ra_unsynced,
    };
    if (bucket.type >= 1 && bucket.type <= 8)
        return tr(names[bucket.type - 1]);
    return bucket.label.empty() ? tr(STR_common_achievements) : bucket.label;
}

std::string bucket_name(const LeaderboardBucket &bucket)
{
    static constexpr string_id_t names[] = { STR_ra_inactive, STR_common_active_4, STR_ra_unsupported, STR_common_all };
    if (bucket.type >= 1 && bucket.type <= 4)
        return tr(names[bucket.type - 1]);
    return bucket.label.empty() ? tr(STR_common_leaderboards) : bucket.label;
}

std::string name_or_mark(const std::string &name) { return name.empty() ? tr(STR_unknown_symbol) : name; }

std::string progress_text(const Achievement &a)
{
    return a.progress.empty() ? trf(STR_progress_percentage, a.percent) : a.progress;
}

bool has_progress(const Achievement &a) { return !a.unlocked() && a.percent >= 1 && a.percent <= 99; }

void draw_progress(const Achievement &a, float x, float y, float w)
{
    fill(x, y, w, dp(5), color::SWITCH_OFF, 2.5f);
    fill(x, y, std::max(w * static_cast<float>(a.percent) / 100, dp(5)), dp(5), color::GREEN, 2.5f);
}

// What the screens of this file have in common: they are drawn again when the
// state or a picture is another one.
class ListScreen : public Screen {
public:
    int next_ms() override { return seen_ == version() && seen_pictures_ == pictures_version() ? -1 : 0; }

protected:
    Pictures pictures_;
    RowList rows_;
    float width_ = 0;       // that the rows are made for

    // Before state(), so that no change is missed.
    void begin()
    {
        seen_ = version();
        seen_pictures_ = pictures_version();
        pictures_.begin();
    }

private:
    Lists lists_;
    unsigned seen_ = 0, seen_pictures_ = 0;
};

std::vector<Hint> list_hints(bool view)
{
    std::vector<Hint> hints = { { "", tr(STR_common_navigate) } };
    if (view)
        hints.push_back({ tr(STR_button_a), tr(STR_common_view) });
    hints.push_back({ tr(STR_button_y), tr(STR_common_refresh) });
    hints.push_back({ tr(STR_button_b), tr(STR_common_back) });
    return hints;
}

class AchievementDialog : public Screen {
public:
    explicit AchievementDialog(Achievement achievement) : a_(std::move(achievement)) { }
    bool is_dialog() const override { return true; }
    int next_ms() override { return seen_ == pictures_version() ? -1 : 0; }

    void draw(float width, float height) override
    {
        seen_ = pictures_version();
        pictures_.begin();
        const float w = std::min(dp(380), width - dp(24)), side = dp(22), room = w - side * 2;
        const std::string title = fit(name_or_mark(a_.title), room, 17, Face::TITLE, 3);
        const std::string state = std::string(tr(a_.unlocked() ? STR_achievements_unlocked : STR_achievements_locked))
            + trf(STR_common_pts_2, a_.points);
        const float progress = has_progress(a_) ? dp(12 + 5 + 5) + line_height(9.5f) : 0;
        const float rest = side * 2 + dp(76 + 14 + 8 + 14 + 15 + 18 + 42) + progress
            + draw_paragraph(0, 0, room, title, 17, 0, Face::TITLE);
        // as much of the description as a small display has room for
        const int lines = static_cast<int>((height - dp(8) - rest) / draw_paragraph(0, 0, room, "A", 12.5f, 0));
        const std::string text = fit(a_.description, room, 12.5f, Face::TEXT, std::clamp(lines, 1, 8));
        const float h = rest + draw_paragraph(0, 0, room, text, 12.5f, 0);
        const float x = (width - w) / 2, top = std::max((height - h) / 2, dp(4));
        fill(x, top, w, h, color::SURFACE, 17);
        outline(x, top, w, h, color::LINE, 1, 17);
        float y = top + side;
        draw_badge(pictures_, a_.picture, x + (w - dp(76)) / 2, y, 76, !a_.unlocked());
        y += dp(76 + 14);
        y += draw_paragraph(x + side, y, room, title, 17, color::TEXT, Face::TITLE, 0.5f) + dp(8);
        y += draw_paragraph(x + side, y, room, text, 12.5f, color::TEXT2, Face::TEXT, 0.5f) + dp(14);

        const ImU32 tint = a_.unlocked() ? color::GREEN : color::TEXT3;
        const float wide = dp(15) + text_width(state, 10, Face::BOLD), from = x + (w - wide) / 2;
        if (a_.unlocked())
            draw_icon(Icon::CHECK, from, y, 15, tint);
        else
            draw_lock(from, y, 15, tint);
        draw_text(from + dp(15), y + (dp(15) - line_height(10, Face::BOLD)) / 2, state, 10, tint, Face::BOLD);
        y += dp(15);
        if (has_progress(a_)) {
            draw_progress(a_, x + side, y + dp(12), room);
            draw_text_in(x + side, y + dp(12 + 5 + 5), room, line_height(9.5f), progress_text(a_), 9.5f, color::TEXT3);
            y += progress;
        }
        y += dp(18);
        fill(x + side, y, room, dp(42), color::SURFACE2, 12);
        outline(x + side, y, room, dp(42), color::TEXT, 2, 12);
        draw_text_in(x + side, y, room, dp(42), tr(STR_common_close), 13, color::WHITE, Face::BOLD);
        if (tapped(x + side, y, room, dp(42)) || (!tapped(x, top, w, h) && tapped(0, 0, width, height)))
            ui_pop(this);
    }

    void key(int code, bool down) override
    {
        if (down && (key_is_accept(code) || key_is_cancel(code)))
            ui_pop(this);
    }

private:
    Achievement a_;
    Pictures pictures_;
    unsigned seen_ = 0;
};

class AchievementsScreen : public ListScreen {
public:
    AchievementsScreen() { refresh_achievements(); }

    void draw(float width, float height) override
    {
        begin();
        const State now = state();
        const bool some = now.signed_in && now.achievements && !now.achievements->empty();
        const float chip = now.title.empty() ? 0 : dp(80);
        const Box place = scaffold(width, height, tr(STR_common_achievements), subtitle(now.title, width - chip),
                                   list_hints(some), [this] { ui_pop(this); });
        if (!now.title.empty()) {
            const std::string count = trf(STR_achievement_count_ratio, now.unlocked, now.total);
            const std::string points = trf(STR_common_pts, now.score);
            const float right = width - dp(16), top = (dp(50) - line_height(12, Face::BOLD) - line_height(9, Face::BOLD)) / 2;
            draw_text(right - text_width(count, 12, Face::BOLD), top, count, 12, color::TEXT, Face::BOLD);
            draw_text(right - text_width(points, 9, Face::BOLD), top + line_height(12, Face::BOLD), points, 9,
                      color::GOLD, Face::BOLD);
        }
        if (!some) {
            rows_.clear();
            list_ = nullptr;
            draw_empty(place, !now.signed_in ? tr(STR_achievements_sign_in_at_settings_retroachievements_to_see)
                              : !now.achievements ? tr(STR_common_loading)
                              : now.title.empty() ? tr(STR_achievements_this_game_isn_t_identified_in_retroachievements)
                                                  : tr(STR_achievements_this_game_has_no_achievements));
            return;
        }
        const Box list = middle(place, LIST_WIDTH);
        if (list_ != now.achievements || width_ != list.w) {
            list_ = now.achievements;
            width_ = list.w;
            build();
        }
        rows_.draw(list);
    }

    void key(int code, bool down) override
    {
        if (!down)
            return;
        if (code == KEY_Y)
            refresh_achievements();
        else if (rows_.key(code) == MenuCursor::CANCEL)
            ui_pop(this);
    }

    static std::string subtitle(const std::string &title, float width)
    {
        return fit(title.empty() ? tr(STR_common_no_game_identified) : title, width - dp(52 + 20), 9, Face::TEXT, 1);
    }

private:
    std::shared_ptr<const std::vector<Bucket>> list_;

    // The picture is 42 dp, and what stands at the right side about 40.
    static constexpr float PAD = 11, PICTURE = 42, RIGHT = 40;
    float room() const { return width_ - dp(ROW_SIDE * 2 + PAD * 3 + PICTURE + RIGHT); }

    void build()
    {
        rows_.clear();
        for (const Bucket &bucket : *list_) {
            rows_.header(trf(STR_label_with_count, bucket_name(bucket), static_cast<int>(bucket.achievements.size())));
            for (const Achievement &a : bucket.achievements) {
                const std::string title = fit(name_or_mark(a.title), room(), 13, Face::BOLD, 2);
                const std::string text = a.description.empty() ? "" : fit(a.description, room(), 11.5f, Face::TEXT, 3);
                float tall = draw_paragraph(0, 0, room(), title, 13, 0, Face::BOLD)
                    + draw_paragraph(0, 0, room(), text, 11.5f, 0);
                if (has_progress(a))
                    tall += dp(6 + 5 + 3) + line_height(9);
                const float row = std::max(tall / dp(1), PICTURE) + PAD * 2;
                // `a` is part of the list, which the row keeps
                rows_.custom(row, [this, list = list_, &a, title, text, tall](const Box &box, bool selected) {
                    draw_row(box, selected, a, title, text, tall);
                }, [&a, list = list_] { ui_push(std::make_unique<AchievementDialog>(a)); });
            }
        }
    }

    void draw_row(const Box &box, bool selected, const Achievement &a, const std::string &title,
                  const std::string &text, float tall)
    {
        const bool won = a.unlocked();
        fill(box.x, box.y, box.w, box.h, won ? color::GREEN_DIM : color::SURFACE, 13);
        outline(box.x, box.y, box.w, box.h, selected ? color::RED : won ? with_alpha(color::GREEN, 89) : color::LINE,
                selected ? 2 : 1, 13);
        draw_badge(pictures_, a.picture, box.x + dp(PAD), box.y + (box.h - dp(PICTURE)) / 2, PICTURE, !won);
        const float x = box.x + dp(PAD * 2 + PICTURE);
        float y = box.y + (box.h - tall) / 2;
        y += draw_paragraph(x, y, room(), title, 13, color::TEXT, Face::BOLD);
        y += draw_paragraph(x, y, room(), text, 11.5f, color::TEXT3);
        if (has_progress(a)) {
            draw_progress(a, x, y + dp(6), room());
            draw_text(x, y + dp(6 + 5 + 3), progress_text(a), 9, color::TEXT3, Face::TEXT, room());
        }
        const float middle = box.x + box.w - dp(RIGHT / 2 + 3), line = line_height(11, Face::BOLD);
        const float top = box.y + (box.h - dp(16 + 2) - line) / 2;
        if (won)
            draw_icon(Icon::CHECK, middle - dp(8), top, 16, color::GREEN);
        else
            draw_lock(middle - dp(8), top, 16, color::TEXT3);
        const std::string points = trf(STR_number_value, a.points);
        draw_text(middle - text_width(points, 11, Face::BOLD) / 2, top + dp(18), points, 11, color::GOLD, Face::BOLD);
    }
};

class EntriesScreen : public ListScreen {
public:
    explicit EntriesScreen(Leaderboard board) : board_(std::move(board)) { fetch_entries(board_.id, false); }

    void draw(float width, float height) override
    {
        begin();
        const State now = state();
        const std::string title = board_.title.empty() ? tr(STR_leaderboards_leaderboard) : board_.title;
        const Box place = scaffold(width, height, fit(title, width - dp(52 + 20), 16, Face::TITLE, 1),
                                   board_.description.empty() ? "" : fit(board_.description, width - dp(52 + 20), 9, Face::TEXT, 1),
                                   { { tr(STR_mappinginfoscreen_l1), tr(around_ ? STR_common_top : STR_leaderboards_around_me) },
                                     { tr(STR_button_b), tr(STR_common_back) } }, [this] { ui_pop(this); });
        const Box list = middle(place, ENTRIES_WIDTH);
        const float tabs = dp(10 + 34 + 10);
        draw_tabs(list.x + dp(16), list.y + dp(10), list.w - dp(32), dp(34));
        const Box below = { list.x, list.y + tabs, list.w, list.h - tabs };
        if (!now.entries || now.entries->empty()) {
            rows_.clear();
            entries_ = nullptr;
            draw_empty(below, !now.entries ? tr(STR_common_loading)
                              : !now.entries_failed ? tr(STR_leaderboards_no_entries_yet)
                              : now.entries_problem.empty() ? tr(STR_common_couldn_t_load_entries) : now.entries_problem);
            return;
        }
        if (entries_ != now.entries || width_ != list.w) {
            const bool other = entries_ != now.entries;
            entries_ = now.entries;
            width_ = list.w;
            rows_.clear();
            for (const Entry &entry : *entries_)
                rows_.custom(28 + 16, [this, list = entries_, &entry](const Box &box, bool selected) {
                    draw_row(box, selected, entry);
                }, [] { });
            if (other)
                rows_.select(0);
        }
        rows_.draw(below);
    }

    void key(int code, bool down) override
    {
        if (!down)
            return;
        if (code == KEY_LEFT || code == KEY_RIGHT || key_is_tab(code) != 0)
            show(!around_);
        else if (code == KEY_Y)
            fetch_entries(board_.id, around_);
        else if (rows_.key(code) == MenuCursor::CANCEL)
            ui_pop(this);
    }

private:
    Leaderboard board_;
    bool around_ = false;
    std::shared_ptr<const std::vector<Entry>> entries_;

    void show(bool around)
    {
        if (around == around_)
            return;
        around_ = around;
        fetch_entries(board_.id, around);
    }

    void draw_tabs(float x, float y, float w, float h)
    {
        fill(x, y, w, h, color::SURFACE, 11);
        for (int i = 0; i < 2; i++) {
            const float half = w / 2, left = x + half * static_cast<float>(i);
            const bool on = around_ == (i == 1);
            if (on)
                fill(left + dp(3), y + dp(3), half - dp(6), h - dp(6), color::SURFACE3, 9);
            draw_text_in(left + dp(6), y, half - dp(12), h, tr(i == 0 ? STR_common_top : STR_leaderboards_around_me), 12.5f,
                         on ? color::TEXT : color::TEXT3, Face::BOLD);
            if (tapped(left, y, half, h))
                show(i == 1);
        }
    }

    void draw_row(const Box &box, bool selected, const Entry &entry)
    {
        fill(box.x, box.y, box.w, box.h, entry.you ? color::GREEN_DIM : color::SURFACE, 12);
        if (selected || entry.you)
            outline(box.x, box.y, box.w, box.h, selected ? color::RED : with_alpha(color::GREEN, 102), selected ? 2 : 1, 12);
        const float x = box.x + dp(12);
        draw_text_in(x, box.y, dp(48), box.h, trf(STR_leaderboard_rank, entry.rank), 12,
                     entry.you ? color::GREEN : color::TEXT3, Face::BOLD, 0);
        draw_avatar(pictures_, entry.picture, entry.user, x + dp(48), box.y + (box.h - dp(28)) / 2, 28);
        const float value = std::min(text_width(entry.value, 12, Face::BOLD), box.w * 0.4f);
        const float name = x + dp(48 + 28 + 10), right = box.x + box.w - dp(12);
        draw_text_in(name, box.y, right - value - dp(8) - name, box.h, entry.user, 13, color::TEXT,
                     entry.you ? Face::BOLD : Face::TEXT, 0);
        draw_text_in(right - value, box.y, value + 1, box.h, entry.value, 12, color::TEXT, Face::BOLD, 1);
    }
};

class LeaderboardsScreen : public ListScreen {
public:
    LeaderboardsScreen() { refresh_leaderboards(); }

    void draw(float width, float height) override
    {
        begin();
        const State now = state();
        const bool some = now.signed_in && now.leaderboards && !now.leaderboards->empty();
        const Box place = scaffold(width, height, tr(STR_common_leaderboards), AchievementsScreen::subtitle(now.title, width),
                                   list_hints(some), [this] { ui_pop(this); });
        if (!some) {
            rows_.clear();
            list_ = nullptr;
            draw_empty(place, !now.signed_in ? tr(STR_leaderboards_sign_in_at_settings_retroachievements_to_see)
                              : !now.leaderboards ? tr(STR_common_loading)
                              : now.title.empty() ? tr(STR_achievements_this_game_isn_t_identified_in_retroachievements)
                                                  : tr(STR_leaderboards_this_game_has_no_leaderboards));
            return;
        }
        const Box list = middle(place, LIST_WIDTH);
        const std::string note = tr(STR_leaderboards_live_tracking_and_submission_require_hardcore);
        const float side = dp(ROW_SIDE), room = list.w - side * 2 - dp(19);
        const float tall = std::max(draw_paragraph(0, 0, room, note, 11, 0), dp(13));
        draw_icon(Icon::HELP, list.x + side, list.y + dp(8) + (tall - dp(13)) / 2, 13, color::TEXT3);
        draw_paragraph(list.x + side + dp(19), list.y + dp(8), room, note, 11, color::TEXT3);
        const float above = tall + dp(8 + 4);
        if (list_ != now.leaderboards || width_ != list.w) {
            list_ = now.leaderboards;
            width_ = list.w;
            build();
        }
        rows_.draw({ list.x, list.y + above, list.w, list.h - above });
    }

    void key(int code, bool down) override
    {
        if (!down)
            return;
        if (code == KEY_Y)
            refresh_leaderboards();
        else if (rows_.key(code) == MenuCursor::CANCEL)
            ui_pop(this);
    }

private:
    std::shared_ptr<const std::vector<LeaderboardBucket>> list_;

    void build()
    {
        rows_.clear();
        const float room = width_ - dp(ROW_SIDE * 2 + 14 + 19 + 11 + 14);
        for (const LeaderboardBucket &bucket : *list_) {
            rows_.header(trf(STR_label_with_count, bucket_name(bucket), static_cast<int>(bucket.leaderboards.size())));
            for (const Leaderboard &board : bucket.leaderboards) {
                const std::string text = board.description.empty() ? "" : fit(board.description, room, 11.5f, Face::TEXT, 2);
                const float tall = line_height(13, Face::BOLD) + draw_paragraph(0, 0, room, text, 11.5f, 0);
                rows_.custom(std::max(tall / dp(1) + 18, 54.0f), [this, list = list_, &board, text, tall](const Box &box, bool selected) {
                    draw_row(box, selected, board, text, tall);
                }, [&board, list = list_] { ui_push(std::make_unique<EntriesScreen>(board)); });
            }
        }
    }

    void draw_row(const Box &box, bool selected, const Leaderboard &board, const std::string &text, float tall)
    {
        fill(box.x, box.y, box.w, box.h, color::SURFACE, 12);
        if (selected)
            outline(box.x, box.y, box.w, box.h, color::RED, 2, 12);
        draw_icon(Icon::LEADERBOARD, box.x + dp(14), box.y + (box.h - dp(19)) / 2, 19, color::TEXT2);
        const float x = box.x + dp(14 + 19 + 11), room = box.x + box.w - dp(14) - x, y = box.y + (box.h - tall) / 2;
        // Only an active one has a value, and none is active in Casual mode.
        const bool live = !board.tracker.empty() && board.state >= 1 && board.state <= 2;
        const float value = live ? text_width(board.tracker, 11, Face::BOLD) + dp(24) : 0;
        draw_text(x, y, name_or_mark(board.title), 13, color::TEXT, Face::BOLD, room - value);
        draw_paragraph(x, y + line_height(13, Face::BOLD), room, text, 11.5f, color::TEXT3);
        if (live) {
            const float h = line_height(11, Face::BOLD) + dp(8), left = box.x + box.w - dp(14) - value + dp(8);
            fill(left, box.y + (box.h - h) / 2, value - dp(8), h, color::GREEN_DIM, 8);
            draw_text(left + dp(8), box.y + (box.h - h) / 2 + dp(4), board.tracker, 11, color::GREEN, Face::BOLD);
        }
    }
};

}
}

ScreenPtr make_achievements_screen() { return std::make_unique<ra::AchievementsScreen>(); }
ScreenPtr make_leaderboards_screen() { return std::make_unique<ra::LeaderboardsScreen>(); }
