#include "settings.h"

#include <cstring>

static std::string nickname_of(const settings_t &settings)
{
    char name[NICKNAME_BYTES];
    settings_nickname(&settings, name);
    return name;
}

void settings_write(PrefsFile &file, const settings_t &s)
{
#define INT(name, field, value) file.put_int(name, s.field);
#define BOOLEAN(name, field, value) file.put_boolean(name, s.field != 0);
#define FLOAT(name, field, value) file.put_float(name, s.field);
#define LONG(name, field, value) file.put_long(name, s.field);
#define STRING(name, field, value) file.put_string(name, s.field);
#define NICKNAME(name, field, value) file.put_string(name, nickname_of(s));
#include "settings_keys.h"
}

static bool same_name(const settings_t &a, const settings_t &b)
{
    return a.nickname_units == b.nickname_units
        && memcmp(a.nickname, b.nickname, a.nickname_units * sizeof *a.nickname) == 0;
}

void settings_write_changes(PrefsFile &file, const settings_t &s, const settings_t &b)
{
#define PUT(same, name, statement) if (same) file.remove(name); else statement;
#define INT(name, field, value) PUT(s.field == b.field, name, file.put_int(name, s.field))
#define BOOLEAN(name, field, value) PUT((s.field != 0) == (b.field != 0), name, file.put_boolean(name, s.field != 0))
#define FLOAT(name, field, value) PUT(s.field == b.field, name, file.put_float(name, s.field))
#define LONG(name, field, value) PUT(s.field == b.field, name, file.put_long(name, s.field))
#define STRING(name, field, value) PUT(strcmp(s.field, b.field) == 0, name, file.put_string(name, s.field))
#define NICKNAME(name, field, value) PUT(same_name(s, b), name, file.put_string(name, nickname_of(s)))
#include "settings_keys.h"
#undef PUT
}

bool settings_equal(const settings_t &first, const settings_t &second)
{
    PrefsFile changes;
    settings_write_changes(changes, first, second);
    return changes.text() == PrefsFile().text();
}

void settings_set_frameskip(settings_t &settings, int type)
{
    settings.frameskip_type = type;
    if (type != 0)
        settings.dynamic_resolution = 0;
}

void settings_set_dynamic_resolution(settings_t &settings, bool on)
{
    settings.dynamic_resolution = on;
    if (on)
        settings.frameskip_type = 0;
}

void settings_set_preset(settings_t &settings, int preset)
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

static std::string path_of(const config_t *config, const char *name)
{
    return std::string(config->folder) + "/" + name + ".xml";
}

extern "C" int config_save(config_t *config, int per_game, const settings_t *settings)
{
    PrefsFile file;
    const settings_t changed = *settings; // it may be config->current
    const std::string path = path_of(config, per_game ? config->game_file : config->global_file);

    if (per_game) {
        settings_write_changes(file, changed, config->global);
        file.put_boolean("_HasPerGame", true);
        config->has_per_game = 1;
        config->current = changed;
    } else {
        file.load(path); // for what is not a setting, such as _FfwdAtStart
        settings_write(file, changed);
        config->global = changed;
        if (!config->has_per_game)
            config->current = changed;
    }
    return file.save(path) ? 0 : -1;
}

extern "C" int config_clear_per_game(config_t *config)
{
    config->has_per_game = 0;
    config->current = config->global;
    return PrefsFile().save(path_of(config, config->game_file)) ? 0 : -1;
}
