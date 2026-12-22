// RaCategory of SettingsScreen.kt: the account and the switches.
#include <algorithm>
#include <memory>

#include "app_api.h"
#include "draw.h"
#include "main_thread.h"
#include "parts.h"

namespace ra {

static constexpr int USER_UNITS = 64, PASSWORD_UNITS = 128;

namespace {
// What the rows need while they are there, and what was typed. The rows hold it,
// so one frame after the last of them it is gone.
struct Shown {
    std::string user, password;
    std::function<void()> changed;
    Pictures pictures;
    unsigned account = 0;

    ~Shown()
    {
        wipe(password);
        pictures.clear();
        forget_pictures();
    }
};
}
static std::shared_ptr<Shown> shown;

void settings_rows_frame()
{
    if (!shown)
        return;
    if (shown.use_count() == 1) {
        shown.reset();
        return;
    }
    const std::shared_ptr<Shown> rows = shown;
    if (rows->account != account_version()) {
        rows->account = account_version();
        const std::function<void()> changed = rows->changed;
        changed();
        ui_redraw();
    }
}

void settings_rows_stop() { shown.reset(); }

// "12,345" as Java's NumberFormat writes it, in both languages
static std::string grouped(int value)
{
    std::string text = std::to_string(value);
    for (int at = static_cast<int>(text.size()) - 3; at > (value < 0 ? 1 : 0); at -= 3)
        text.insert(static_cast<size_t>(at), ",");
    return text;
}

static std::string trimmed(const std::string &text)
{
    const size_t from = text.find_first_not_of(" \t"), to = text.find_last_not_of(" \t");
    return from == std::string::npos ? "" : text.substr(from, to + 1 - from);
}

// The app says that only an encrypted token is stored. Here it is a file that
// only its owner can read, so only the first half of the sentence is true.
static std::string password_note()
{
    const std::string text = tr(STR_settings_your_password_is_not_saved_only_an_encrypted);
    return text.substr(0, std::min(text.find(';'), text.find("\xef\xbc\x9b")));
}

static void draw_profile(Shown &rows, const State &now, const Box &box)
{
    rows.pictures.begin();
    fill(box.x, box.y, box.w, box.h, color::SURFACE2, 13);
    outline(box.x, box.y, box.w, box.h, with_alpha(color::GOLD, 89), 1, 13);
    draw_avatar(rows.pictures, now.avatar, now.user, box.x + dp(14), box.y + (box.h - dp(46)) / 2, 46);
    const float x = box.x + dp(14 + 46 + 13), room = box.x + box.w - dp(14) - x;
    const float pill = line_height(10, Face::BOLD) + dp(6);
    const float tall = dp(12) + dp(2) + line_height(16, Face::TITLE) + dp(6) + pill;
    float y = box.y + (box.h - tall) / 2;
    draw_icon(Icon::TROPHY, x, y, 12, color::GOLD);
    draw_text(x + dp(17), y + (dp(12) - line_height(9, Face::BOLD)) / 2, tr(STR_common_retroachievements), 9, color::GOLD,
              Face::BOLD);
    y += dp(14);
    draw_text(x, y, now.user.empty() ? tr(STR_unknown_symbol) : now.user, 16, color::TEXT, Face::TITLE, room);
    y += line_height(16, Face::TITLE) + dp(6);
    float at = x;
    for (bool hardcore : { true, false }) {
        const std::string text = hardcore ? trf(STR_settings_hardcore, grouped(now.hardcore_score))
                                          : trf(STR_settings_casual, grouped(now.score));
        const ImU32 tint = hardcore ? color::GOLD : color::GREEN;
        const float w = text_width(text, 10, Face::BOLD) + dp(16);
        fill(at, y, w, pill, with_alpha(tint, 41), 8);
        draw_text(at + dp(8), y + dp(3), text, 10, tint, Face::BOLD);
        at += w + dp(6);
    }
}

static void account_rows(RowList &list, const std::shared_ptr<Shown> &rows)
{
    const State now = state();
    list.header(tr(STR_settings_account));
    if (now.signed_in) {
        list.custom(82, [rows, now](const Box &box, bool) { draw_profile(*rows, now, box); }, nullptr);
        list.nav(tr(STR_settings_sign_out), "", [rows] {
            sign_out();
            ui_redraw();
        });
        return;
    }
    list.entry(tr(STR_settings_retroachievements_username), "", rows->user, USER_UNITS, false,
               [rows](const std::string &text) {
                   rows->user = text;
                   rows->changed();
               });
    list.entry(tr(STR_settings_password), password_note(), rows->password, PASSWORD_UNITS, true,
               [rows](const std::string &text) {
                   rows->password = text;
                   rows->changed();
               });
    const bool busy = now.status == State::SIGNING_IN || now.status == State::RESUMING;
    list.nav(tr(STR_settings_sign_in), "", [rows] {
        const std::string user = trimmed(rows->user);
        if (user.empty() || rows->password.empty())
            return;
        sign_in(user, rows->password);
        wipe(rows->password);
        rows->changed();
    });
    if (busy || trimmed(rows->user).empty() || trimmed(rows->password).empty())
        list.disable();
    std::string status;
    if (busy)
        status = tr(now.status == State::SIGNING_IN ? STR_ra_signing_in : STR_ra_resuming_session);
    else if (now.status == State::FAILED)
        status = now.problem.empty() ? tr(STR_ra_sign_in_failed) : now.problem;
    if (!status.empty())
        list.custom(32, [rows, status](const Box &box, bool) {
            const float room = box.w - dp(8);
            draw_paragraph(box.x + dp(4), box.y + dp(2), room, fit(status, room, 10, Face::TEXT, 2), 10, color::GREEN);
        }, nullptr);
}

static void switch_rows(RowList &list, const std::shared_ptr<Shown> &rows)
{
    const auto add = [&](string_id_t title, string_id_t text, bool Settings::*which) {
        list.toggle(tr(title), tr(text), settings().*which, [rows, which](bool on) {
            Settings changed = settings();
            changed.*which = on;
            if (!change_settings(changed))
                ui_message(trf(STR_state_could_not_save_to, app_prefs_folder()));
            rows->changed();
        });
    };
    list.header(tr(STR_common_achievements));
    add(STR_settings_enable_retroachievements, STR_settings_identifies_the_game_and_tracks_your, &Settings::enabled);
    add(STR_settings_notification_on_unlock, STR_settings_shows_an_alert_when_you_earn_an_achievement,
        &Settings::notifications);
    add(STR_settings_sound_on_unlock, STR_settings_plays_a_sound_when_you_earn_an_achievement, &Settings::sound);
    list.header(tr(STR_settings_advanced));
    add(STR_settings_encore_mode, STR_settings_lets_you_re_unlock_achievements_you_already, &Settings::encore);
    add(STR_settings_unofficial_achievements, STR_settings_includes_in_development_unverified_achievements,
        &Settings::unofficial);
    add(STR_settings_spectator_mode, STR_settings_tracks_achievements_without_sending_unlocks, &Settings::spectator);
    list.header(tr(STR_settings_debug));
    add(STR_settings_show_rich_presence_on_screen, STR_settings_overlays_your_current_retroachievements_rich,
        &Settings::show_rich_presence);
}

}

void ra_settings_rows(RowList &list, std::function<void()> changed)
{
    using namespace ra;
    if (!shown) {
        shown = std::make_shared<Shown>();
        resume(); // once, not for each change
    }
    const std::shared_ptr<Shown> rows = shown;
    rows->changed = std::move(changed);
    rows->account = account_version();
    account_rows(list, rows);
    switch_rows(list, rows);
}
