// PresetsScreen.kt. The rows about how a screen fills its panel are not here:
// they only act while a second display is attached. Their values stay.
#include "presets.h"

#include "app_api.h"
#include "parts.h"
#include "widgets.h"

void preset_apply(settings_t &settings, int preset)
{
    settings.dual_screen_preset = preset;
    if (preset == 0)
        return;
    settings.single_screen = 1;
    settings.single_bottom = preset == 2;
    settings.layout = LAYOUT_FULL;
    settings.swap_screens = 0;
    settings.external_display_type = 2;
    settings.external_display_screen = preset == 1;
}

namespace {

constexpr float TITLE = 13.5f, TEXT = 11.5f, PAD_X = 14, PAD_Y = 11, CHECK_SIZE = 20;

class PresetsScreen : public Screen {
public:
    void draw(float width, float height) override
    {
        if (width != width_) { // the rows' heights depend on it
            width_ = width;
            build();
        }
        const bool off = app_settings()->dual_screen_preset == 0;
        const Box place = scaffold(width, height, tr(STR_common_dual_screen_presets),
                                   tr(off ? STR_presets_disabled : STR_common_active_3),
                                   { { "", tr(STR_common_navigate) },
                                     { tr(STR_button_a), tr(STR_common_change) },
                                     { tr(STR_button_b), tr(STR_common_back) } },
                                   [this] { ui_pop(this); });
        rows_.draw(place);
    }

    void key(int code, bool down) override
    {
        if (down && rows_.key(code) == MenuCursor::CANCEL)
            ui_pop(this);
    }

private:
    RowList rows_;
    float width_ = 0;

    void change(void (*function)(settings_t *, void *), int value)
    {
        if (app_persist_display(function, &value) != 0)
            ui_message(trf(STR_state_could_not_save_to, app_prefs_folder()));
        build();
    }

    void build()
    {
        static const struct {
            string_id_t name, text;
        } presets[PRESETS] = {
            { STR_presets_disabled_manual_layout, STR_presets_the_screen_settings_apply_exactly_as },
            { STR_presets_top_here_bottom_on_tv, STR_presets_top_screen_on_the_device_bottom_screen_on_the },
            { STR_presets_bottom_here_top_on_tv, STR_presets_bottom_screen_on_the_device_top_screen_on_the },
        };
        const settings_t *settings = app_settings();
        const int current = settings->dual_screen_preset;
        rows_.clear();
        if (current == 0)
            rows_.header(tr(STR_presets_presets_disabled_the_layout_settings_apply_as));
        rows_.header(tr(STR_common_preset));
        const float room = width_ - dp(18 * 2 + PAD_X * 2 + CHECK_SIZE + 8);
        for (int i = 0; i < PRESETS; i++) {
            const char *name = tr(presets[i].name), *text = tr(presets[i].text);
            const float inner = draw_paragraph(0, 0, room, name, TITLE, 0) + draw_paragraph(0, 0, room, text, TEXT, 0);
            rows_.custom(inner / dp(1) + 2 + PAD_Y * 2, [=](const Box &place, bool selected) {
                fill(place.x, place.y, place.w, place.h, color::SURFACE, 12);
                if (selected)
                    outline(place.x, place.y, place.w, place.h, color::RED, 2, 12);
                float y = place.y + dp(PAD_Y);
                y += draw_paragraph(place.x + dp(PAD_X), y, room, name, TITLE, color::TEXT) + dp(2);
                draw_paragraph(place.x + dp(PAD_X), y, room, text, TEXT, color::TEXT3);
                if (i == current)
                    draw_icon(Icon::CHECK, place.x + place.w - dp(PAD_X + CHECK_SIZE),
                              place.y + (place.h - dp(CHECK_SIZE)) / 2, CHECK_SIZE, color::GREEN);
            }, [this, i] {
                change([](settings_t *s, void *value) { preset_apply(*s, *static_cast<int *>(value)); }, i);
            });
        }
        rows_.header(tr(STR_common_scaling));
        rows_.toggle(tr(STR_common_integer_scale), tr(STR_common_scales_by_a_whole_number_so_a_ds_pixel_is),
                     settings->integer_scale != 0, [this](bool on) {
                         change([](settings_t *s, void *value) { s->integer_scale = *static_cast<int *>(value); }, on);
                     });
        if (current == 0)
            rows_.disable();
    }
};

}

ScreenPtr make_presets_screen() { return std::make_unique<PresetsScreen>(); }
