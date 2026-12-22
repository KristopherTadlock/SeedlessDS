// Nothing yet: the part that writes these screens replaces this file.
#include "parts.h"

ScreenPtr make_settings_screen(bool per_game)
{
    return make_empty_screen(per_game ? STR_common_game_settings : STR_common_settings);
}

ScreenPtr make_state_screen(bool load) { return make_empty_screen(load ? STR_common_load_state : STR_common_save_state); }
ScreenPtr make_cheats_screen() { return make_empty_screen(STR_common_cheats); }
ScreenPtr make_help_screen() { return make_empty_screen(STR_common_help); }
