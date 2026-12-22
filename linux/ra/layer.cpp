// The pop-ups of RetroAchievements over the game and the screens: Ra...Overlay
// and the others of AchievementsScreen.kt. They never take a key or a touch, and
// the game goes on under them. While none is there, visible() is one comparison.
#include <algorithm>
#include <map>
#include <optional>

#include <SDL.h>

#include "draw.h"
#include "layer.h"
#include "main_thread.h"
#include "ui.h"

namespace ra {

static constexpr Uint32 WELCOME_MS = 2600, NOW_PLAYING_MS = 4800, UNLOCK_MS = 4500, SCOREBOARD_MS = 6000;
static constexpr Uint32 MASTERY_MS = 6500, CHALLENGE_MS = 1600, TOAST_MS = 2500;
static constexpr ImU32 DARK = color::argb(0xcc0b0a0d), GOLD_LINE = with_alpha(color::GOLD, 89);
static constexpr ImU32 WHITE_62 = with_alpha(color::WHITE, 158);

namespace {
struct Card {
    Uint32 until = 0;
    std::string picture, name;  // name: for the letter of an avatar
    bool round = false;
    Icon icon = Icon::TROPHY;
    std::string eyebrow, title, text;
    int lines = 1;
};
struct Challenge {
    std::string picture;
    enum { NOW, WON, LOST } phase = NOW;
    Uint32 until = 0;
};
struct Layer {
    bool any = false;
    // over everything
    std::optional<Card> unlock, welcome, now_playing, scoreboard, mastery;
    // over the game only
    std::map<int, Challenge> challenges;
    std::map<int, std::string> trackers;
    std::optional<Notice> progress;
    std::string presence, toast;
    Uint32 toast_until = 0;

    Pictures pictures;

    bool cards() const { return unlock || welcome || scoreboard || mastery; }
    bool over_game() const
    {
        return !challenges.empty() || !trackers.empty() || progress || !presence.empty() || !toast.empty();
    }
};
}
static Layer layer;

static bool passed(Uint32 time) { return static_cast<Sint32>(SDL_GetTicks() - time) >= 0; }

static void welcome()
{
    const State now = state();
    if (now.title.empty())
        return;
    Card first;
    first.until = SDL_GetTicks() + WELCOME_MS;
    first.picture = now.avatar;
    first.name = now.user;
    first.round = true;
    first.eyebrow = tr(STR_common_retroachievements);
    first.title = trf(STR_achievements_welcome, now.user.empty() ? tr(STR_achievements_player) : now.user);
    first.text = now.score > 0 ? trn(PLURAL_achievements_points_casual, now.score, now.score)
                               : tr(STR_achievements_casual_mode);
    Card second;
    second.picture = now.picture;
    second.icon = Icon::PLAY;
    second.eyebrow = tr(STR_achievements_now_playing);
    second.title = now.title;
    second.text = trn(PLURAL_achievements_achievements_casual, now.total, now.unlocked, now.total);
    layer.welcome = first;
    layer.now_playing = second;
}

static void unlock(const Notice &notice)
{
    Card card;
    card.until = SDL_GetTicks() + UNLOCK_MS;
    card.picture = notice.picture;
    card.eyebrow = notice.points > 0 ? trf(STR_achievements_achievement_unlocked, notice.points)
                                     : tr(STR_achievements_achievement_unlocked_2);
    card.title = notice.title;
    card.text = notice.text;
    card.lines = 2;
    layer.unlock = card;
}

static void scoreboard(const Notice &notice)
{
    Card card;
    card.until = SDL_GetTicks() + SCOREBOARD_MS;
    card.icon = Icon::LEADERBOARD;
    card.eyebrow = tr(STR_achievements_leaderboard);
    card.title = notice.title.empty() ? tr(STR_achievements_result_submitted) : notice.title;
    card.text = trf(STR_achievements_rank_of, notice.rank, notice.total, notice.text);
    layer.scoreboard = card;
}

static void mastery(const Notice &notice)
{
    const State now = state();
    Card card;
    card.until = SDL_GetTicks() + MASTERY_MS;
    card.picture = notice.subset && !notice.picture.empty() ? notice.picture : now.picture;
    if (notice.subset) {
        card.eyebrow = tr(STR_achievements_subset_completed);
        card.title = notice.title.empty() ? tr(STR_ra_subset_complete) : notice.title;
        card.text = tr(STR_achievements_all_achievements_earned_casual);
    } else {
        card.eyebrow = tr(STR_achievements_game_completed);
        card.title = now.title.empty() ? tr(STR_ra_game_complete) : now.title;
        card.text = trn(PLURAL_achievements_all_achievements_earned_casual_2, now.total, now.total);
    }
    layer.mastery = card;
}

void layer_notice(const Notice &notice)
{
    switch (notice.kind) {
    case Notice::WELCOME: welcome(); break;
    case Notice::UNLOCK: unlock(notice); break;
    case Notice::SCOREBOARD: scoreboard(notice); break;
    case Notice::MASTERY: mastery(notice); break;
    case Notice::CHALLENGE: layer.challenges[notice.id] = { notice.picture, Challenge::NOW, 0 }; break;
    case Notice::CHALLENGE_OVER: {
        auto found = layer.challenges.find(notice.id);
        const bool won = notice.points != 0;
        if (found != layer.challenges.end() && (won || found->second.phase == Challenge::NOW)) {
            found->second.phase = won ? Challenge::WON : Challenge::LOST;
            found->second.until = SDL_GetTicks() + CHALLENGE_MS;
        }
        break;
    }
    case Notice::PROGRESS: layer.progress = notice; break;
    case Notice::PROGRESS_OVER: layer.progress.reset(); break;
    case Notice::TRACKER: layer.trackers[notice.id] = notice.text; break;
    case Notice::TRACKER_OVER: layer.trackers.erase(notice.id); break;
    case Notice::FAILED_ATTEMPT:
        layer.toast = tr(STR_ra_leaderboard_attempt_failed);
        layer.toast_until = SDL_GetTicks() + TOAST_MS;
        break;
    case Notice::PRESENCE: layer.presence = notice.text; break;
    case Notice::RUNTIME_OVER:
        layer.challenges.clear();
        layer.trackers.clear();
        break;
    case Notice::GAME_OVER: layer_stop(); break;
    case Notice::SIGNED_IN: break;
    }
    layer.any = layer.cards() || layer.over_game();
}

// also before OpenGL goes
void layer_stop()
{
    layer.pictures.clear();
    layer = Layer();
}

static void expire()
{
    for (std::optional<Card> *card : { &layer.unlock, &layer.scoreboard, &layer.mastery })
        if (*card && passed((*card)->until))
            card->reset();
    if (layer.welcome && passed(layer.welcome->until)) {
        layer.welcome = layer.now_playing;
        layer.now_playing.reset();
        if (layer.welcome)
            layer.welcome->until = SDL_GetTicks() + NOW_PLAYING_MS;
    }
    std::erase_if(layer.challenges, [](const auto &item) {
        return item.second.phase != Challenge::NOW && passed(item.second.until);
    });
    if (!layer.toast.empty() && passed(layer.toast_until))
        layer.toast.clear();
    layer.any = layer.cards() || layer.over_game();
    if (!layer.any)
        layer.pictures.clear();
}

static int visible()
{
    if (!layer.any)
        return 0;
    expire();
    return layer.cards() || (layer.over_game() && !ui_is_open());
}

static int next_ms()
{
    int next = -1;
    auto sooner = [&](Uint32 time) {
        const int ms = std::max(static_cast<int>(static_cast<Sint32>(time - SDL_GetTicks())), 0);
        next = next < 0 ? ms : std::min(next, ms);
    };
    for (const std::optional<Card> *card : { &layer.unlock, &layer.welcome, &layer.scoreboard, &layer.mastery })
        if (*card)
            sooner((*card)->until);
    return next;
}

// --- drawing ---

static void draw_picture(const Card &card, float x, float y, float size_dp, float radius_dp)
{
    if (card.round) {
        draw_avatar(layer.pictures, card.picture, card.name, x, y, size_dp);
        return;
    }
    const float size = dp(size_dp);
    const ImTextureID texture = layer.pictures.get(card.picture);
    if (texture != 0) {
        draw_image(texture, x, y, size, size, radius_dp);
        return;
    }
    fill(x, y, size, size, with_alpha(color::GOLD, 46), radius_dp);
    draw_icon(card.icon, x + size * 0.23f, y + size * 0.23f, size_dp * 0.54f, color::GOLD);
}

// RaCard. `y` is its upper side, or its lower one with `up`. Returns the height.
static float draw_card(const Card &card, float width, float y, bool up)
{
    const float most = std::min(dp(400), width - dp(24)), side = dp(12), picture = dp(48);
    const float room = most - side * 2 - picture - dp(12);
    const std::string text = card.text.empty() ? "" : fit(card.text, room, 11.5f, Face::TEXT, card.lines);
    const float eyebrow = dp(12 + 5) + text_width(card.eyebrow, 9, Face::BOLD);
    float wide = std::max(eyebrow, text_width(card.title, 15, Face::TITLE));
    float text_tall = 0;
    if (!text.empty()) {
        text_tall = draw_paragraph(0, 0, room, text, 11.5f, 0);
        wide = std::max(wide, text_width(text, 11.5f));
    }
    wide = std::min(wide, room);
    const float lines = std::max(line_height(9, Face::BOLD), dp(12)) + dp(2) + line_height(15, Face::TITLE) + text_tall;
    const float w = side * 2 + picture + dp(12) + wide, h = std::max(picture, lines) + side * 2;
    const float x = (width - w) / 2, top = up ? y - h : y;
    fill(x, top, w, h, color::argb(0xf21e1d24), 15);
    outline(x, top, w, h, GOLD_LINE, 1, 15);
    draw_picture(card, x + side, top + (h - picture) / 2, 48, 10);

    const float at = x + side + picture + dp(12);
    float line = top + (h - lines) / 2;
    const float first = std::max(line_height(9, Face::BOLD), dp(12));
    draw_icon(card.icon, at, line + (first - dp(12)) / 2, 12, color::GOLD);
    draw_text(at + dp(17), line + (first - line_height(9, Face::BOLD)) / 2, card.eyebrow, 9, color::GOLD, Face::BOLD,
              wide - dp(17), 0.8f);
    line += first + dp(2);
    draw_text(at, line, card.title, 15, color::WHITE, Face::TITLE, wide + 1);
    line += line_height(15, Face::TITLE);
    if (!text.empty())
        draw_paragraph(at, line, room, text, 11.5f, WHITE_62);
    return h;
}

static void draw_mastery(const Card &card, float width, float height)
{
    const float most = std::min(dp(420), width - dp(32)), room = most - dp(44);
    const std::string title = fit(card.title, room, 17, Face::TITLE, 2);
    const float eyebrow = dp(15 + 6) + text_width(card.eyebrow, 10, Face::BOLD);
    const float wide = std::min(std::max({ eyebrow, text_width(title, 17, Face::TITLE), text_width(card.text, 12),
                                           dp(76) }) + 1, room); // a line of just this width would be broken
    const float title_tall = draw_paragraph(0, 0, room, title, 17, 0, Face::TITLE);
    const float text_tall = draw_paragraph(0, 0, room, card.text, 12, 0);
    const float w = wide + dp(44), h = dp(18 + 15 + 14 + 76 + 12 + 4 + 18) + title_tall + text_tall;
    const float x = (width - w) / 2, top = (height - h) / 2;
    fill(x, top, w, h, color::argb(0xf2141317), 17);
    outline(x, top, w, h, color::GOLD, 1.5f, 17);
    float y = top + dp(18);
    const float from = x + (w - std::min(eyebrow, wide)) / 2;
    draw_icon(Icon::TROPHY, from, y, 15, color::GOLD);
    draw_text(from + dp(21), y + (dp(15) - line_height(10, Face::BOLD)) / 2, card.eyebrow, 10, color::GOLD, Face::BOLD,
              wide - dp(21) + 1, 0.8f);
    y += dp(15 + 14);
    draw_picture(card, x + (w - dp(76)) / 2, y, 76, 14);
    y += dp(76 + 12);
    y += draw_paragraph(x + dp(22), y, wide, title, 17, color::WHITE, Face::TITLE, 0.5f) + dp(4);
    draw_paragraph(x + dp(22), y, wide, card.text, 12, WHITE_62, Face::TEXT, 0.5f);
}

static void draw_over_game(float width, float height)
{
    if (!layer.presence.empty()) {
        const float w = std::min(text_width(layer.presence, 10), std::min(dp(280), width - dp(32)));
        const float x = (width - w) / 2, y = dp(60), h = line_height(10);
        fill(x - dp(8), y, w + dp(16), h + dp(8), color::argb(0x8c000000), 8);
        draw_text(x, y + dp(4), layer.presence, 10, with_alpha(color::WHITE, 217), Face::TEXT, w + 1);
    }

    const int badges = static_cast<int>(std::min<size_t>(layer.challenges.size(), 8));
    float x = width - dp(8) - dp(40) * static_cast<float>(badges) - dp(6) * static_cast<float>(std::max(badges - 1, 0));
    int count = 0;
    for (const auto &[id, challenge] : layer.challenges) {
        if (count++ == badges)
            break;
        const ImU32 ring = challenge.phase == Challenge::WON ? color::GREEN
            : challenge.phase == Challenge::LOST ? color::RED : color::argb(0x59ffffff);
        fill(x, dp(64), dp(40), dp(40), color::argb(0x66000000), 11);
        draw_badge(layer.pictures, challenge.picture, x + dp(3), dp(67), 34, challenge.phase == Challenge::LOST);
        outline(x, dp(64), dp(40), dp(40), ring, 2, 11);
        x += dp(40 + 6);
    }

    float y = dp(116);
    count = 0;
    for (const auto &[id, value] : layer.trackers) {
        if (count++ == 4)
            break;
        const float w = dp(8 + 12 + 5 + 8) + text_width(value, 11, Face::BOLD), h = line_height(11, Face::BOLD) + dp(8);
        const float left = width - dp(8) - w;
        fill(left, y, w, h, DARK, 8);
        draw_clock(left + dp(8), y + (h - dp(12)) / 2, 12, color::GOLD);
        draw_text(left + dp(25), y + dp(4), value, 11, color::WHITE, Face::BOLD);
        y += h + dp(4);
    }

    if (layer.progress) {
        const Notice &item = *layer.progress;
        const float room = std::min(std::max(text_width(item.title, 11), text_width(item.text, 11, Face::BOLD)), dp(170));
        const float text = line_height(11) + line_height(11, Face::BOLD);
        const float w = dp(10 + 24 + 8 + 10) + room, h = std::max(text, dp(24)) + dp(12);
        const float left = (width - w) / 2, top = height - dp(72 + 8) - h;
        fill(left, top, w, h, DARK, 20);
        draw_badge(layer.pictures, item.picture, left + dp(10), top + (h - dp(24)) / 2, 24);
        draw_text(left + dp(42), top + (h - text) / 2, item.title, 11, color::WHITE, Face::TEXT, room + 1);
        draw_text(left + dp(42), top + (h - text) / 2 + line_height(11), item.text, 11, color::GOLD, Face::BOLD, room + 1);
    }

    if (!layer.toast.empty()) {
        const float w = std::min(text_width(layer.toast, 12, Face::BOLD), width - dp(48)), h = line_height(12, Face::BOLD);
        const float left = (width - w) / 2, top = height - dp(120 + 8 + 12) - h;
        fill(left - dp(12), top, w + dp(24), h + dp(12), with_alpha(color::RED, 235), 10);
        draw_text(left, top + dp(6), layer.toast, 12, color::WHITE, Face::BOLD, w + 1);
    }
}

static void draw(int wide, int high)
{
    const float width = static_cast<float>(wide), height = static_cast<float>(high);
    layer.pictures.begin();
    if (!ui_is_open())
        draw_over_game(width, height);
    float y = dp(12);
    if (layer.unlock)
        y += draw_card(*layer.unlock, width, y, false) + dp(8);
    if (layer.welcome)
        draw_card(*layer.welcome, width, y, false);
    if (layer.scoreboard)
        draw_card(*layer.scoreboard, width, height - dp(12), true);
    if (layer.mastery)
        draw_mastery(*layer.mastery, width, height);
}

}

extern "C" {
const layer_t ra_layer = { ra::visible, ra::draw, nullptr, ra::next_ms };
}
