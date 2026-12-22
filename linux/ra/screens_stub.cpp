// Nothing yet: see stubs.c.
#include "parts.h"

ScreenPtr make_achievements_screen() { return make_empty_screen(STR_common_achievements); }
ScreenPtr make_leaderboards_screen() { return make_empty_screen(STR_common_leaderboards); }
void ra_settings_rows(RowList &rows, std::function<void()> changed) { (void)rows; (void)changed; }
