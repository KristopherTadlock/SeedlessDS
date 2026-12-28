#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "seedless.h"

#define PREFS_BYTES_MAX (16 << 20)

/* --- the file --- */

static char *read_text(const char *path)
{
    FILE *file = fopen(path, "rb");
    char *text = NULL;
    size_t used = 0, room = 16384;
    int whole = 0;

    if (file == NULL)
        return NULL;
    while (!whole && room <= PREFS_BYTES_MAX) {
        char *larger = realloc(text, room);
        if (larger == NULL)
            break;
        text = larger;
        used += fread(text + used, 1, room - used - 1, file);
        if (used < room - 1) {
            if (ferror(file))
                break;
            whole = 1;
        }
        room *= 2;
    }
    fclose(file);
    if (whole) {
        text[used] = 0;
        if (strlen(text) == used)
            return text;
    }
    free(text);
    return NULL;
}

static size_t put_utf8(char *out, uint32_t c)
{
    if (c < 0x80) {
        out[0] = (char)c;
        return 1;
    }
    if (c < 0x800) {
        out[0] = (char)(0xc0 | c >> 6);
        out[1] = (char)(0x80 | (c & 63));
        return 2;
    }
    if (c < 0x10000) {
        out[0] = (char)(0xe0 | c >> 12);
        out[1] = (char)(0x80 | (c >> 6 & 63));
        out[2] = (char)(0x80 | (c & 63));
        return 3;
    }
    out[0] = (char)(0xf0 | c >> 18);
    out[1] = (char)(0x80 | (c >> 12 & 63));
    out[2] = (char)(0x80 | (c >> 6 & 63));
    out[3] = (char)(0x80 | (c & 63));
    return 4;
}

/* "&#...;" at `text`; its length, or 0 */
static size_t character_reference(const char *text, uint32_t *value)
{
    char *end;
    if (strncmp(text, "&#", 2) != 0)
        return 0;
    int hex = text[2] == 'x';
    const char *digits = text + 2 + hex;
    if (hex ? strspn(digits, "0123456789abcdefABCDEF") == 0 : strspn(digits, "0123456789") == 0)
        return 0;
    unsigned long c = strtoul(digits, &end, hex ? 16 : 10);
    if (*end != ';' || c == 0 || c > 0x10ffff)
        return 0;
    *value = (uint32_t)c;
    return (size_t)(end + 1 - text);
}

/* Replaces entities in place; the result is never longer. */
static void decode(char *text)
{
    static const struct {
        const char *name;
        char c;
    } names[] = { { "&amp;", '&' }, { "&lt;", '<' }, { "&gt;", '>' }, { "&quot;", '"' }, { "&apos;", '\'' } };
    char *out = strchr(text, '&');

    if (out == NULL)
        return;
    for (const char *in = out; *in;) {
        uint32_t c = 0, low = 0;
        size_t length = character_reference(in, &c);
        if (length != 0) {
            /* Android writes a character outside the first plane as two */
            size_t second = c >= 0xd800 && c < 0xdc00 ? character_reference(in + length, &low) : 0;
            if (second != 0 && low >= 0xdc00 && low < 0xe000) {
                c = 0x10000 + ((c - 0xd800) << 10) + (low - 0xdc00);
                length += second;
            }
            out += put_utf8(out, c);
            in += length;
            continue;
        }
        size_t i = 0;
        if (*in == '&')
            for (; i < sizeof names / sizeof *names; i++)
                if (strncmp(in, names[i].name, strlen(names[i].name)) == 0)
                    break;
        if (*in == '&' && i < sizeof names / sizeof *names) {
            *out++ = names[i].c;
            in += strlen(names[i].name);
        } else {
            *out++ = *in++;
        }
    }
    *out = 0;
}

/* The value of the attribute `name` of a tag, and the quote behind it. */
static char *attribute(char *tag, const char *name, char **end)
{
    const char *blanks = " \t\r\n";
    size_t length = strlen(name);

    tag += strcspn(tag, blanks);
    for (;;) {
        tag += strspn(tag, blanks);
        char *start = tag;
        tag += strcspn(tag, " \t\r\n=");
        size_t used = (size_t)(tag - start);
        tag += strspn(tag, blanks);
        if (used == 0 || *tag != '=')
            return NULL;
        tag++;
        tag += strspn(tag, blanks);
        char quote = *tag;
        if (quote != '"' && quote != '\'')
            return NULL;
        char *value = ++tag;
        tag = strchr(tag, quote);
        if (tag == NULL)
            return NULL;
        if (used == length && strncmp(start, name, length) == 0) {
            *end = tag;
            return value;
        }
        tag++;
    }
}

/* the '>' that ends a tag, past any in its attributes */
static char *tag_end(char *tag)
{
    char quote = 0;
    for (; *tag; tag++) {
        if (quote) {
            if (*tag == quote)
                quote = 0;
        } else if (*tag == '"' || *tag == '\'') {
            quote = *tag;
        } else if (*tag == '>') {
            return tag;
        }
    }
    return NULL;
}

/* `count` is for a set, whose texts are decoded already. */
static int add(prefs_t *prefs, char *name, char *value, pref_type_t type, size_t count)
{
    if ((prefs->count & 63) == 0) {
        pref_t *larger = realloc(prefs->items, (prefs->count + 64) * sizeof *larger);
        if (larger == NULL)
            return -1;
        prefs->items = larger;
    }
    decode(name);
    if (type != PREF_SET)
        decode(value);
    prefs->items[prefs->count++] = (pref_t){ .name = name, .value = value, .type = type, .count = count };
    return 0;
}

/* Puts the texts of a set one behind the other at its start. */
static int parse_set(char *text, size_t *count)
{
    char *out = text;

    for (char *in = text; (in = strstr(in, "<string")) != NULL;) {
        char *end = tag_end(in + 1);
        if (end == NULL)
            return -1;
        char *value = end + 1;
        if (end[-1] == '/') {
            *end = 0;
            value = end;
            in = end + 1;
        } else {
            in = strstr(value, "</string>");
            if (in == NULL)
                return -1;
            *in = 0;
            in += sizeof "</string>" - 1;
        }
        decode(value);
        size_t length = strlen(value) + 1;
        memmove(out, value, length);
        out += length;
        ++*count;
    }
    return 0;
}

static int parse(prefs_t *prefs)
{
    static const struct {
        const char *name;
        pref_type_t type;
    } types[] = {
        { "int", PREF_INT }, { "long", PREF_LONG }, { "float", PREF_FLOAT }, { "boolean", PREF_BOOLEAN },
    };
    char *at = prefs->text;
    int in_map = 0;

    while ((at = strchr(at, '<')) != NULL) {
        char *tag = at + 1;
        if (strncmp(tag, "!--", 3) == 0) {
            at = strstr(tag, "-->");
            if (at == NULL)
                return -1;
            continue;
        }
        char *end = tag_end(tag);
        if (end == NULL)
            return -1;
        *end = 0;
        at = end + 1;
        size_t length = strcspn(tag, " \t\r\n/");
        int closed = end > tag && end[-1] == '/';
#define IS(text) (length == sizeof(text) - 1 && strncmp(tag, text, length) == 0)
        if (*tag == '?')
            continue;
        if (strcmp(tag, "/map") == 0)
            return in_map ? 0 : -1;
        if (IS("map")) {
            if (closed)
                return 0;
            in_map = 1;
            continue;
        }
        if (!in_map)
            return -1;
        if (IS("string")) {
            char *name_end = NULL;
            char *name = attribute(tag, "name", &name_end);
            char *text = at;
            if (!closed) {
                at = strstr(at, "</string>");
                if (at == NULL)
                    return -1;
                *at = 0;
                at += sizeof "</string>" - 1;
            }
            if (name == NULL)
                continue;
            *name_end = 0;
            if (add(prefs, name, closed ? end : text, PREF_STRING, 0) != 0)
                return -1;
        } else if (IS("set")) {
            char *name_end = NULL, *name = attribute(tag, "name", &name_end), *text = at;
            size_t count = 0;
            if (!closed) {
                at = strstr(at, "</set>");
                if (at == NULL)
                    return -1;
                *at = 0;
                at += sizeof "</set>" - 1;
                if (parse_set(text, &count) != 0)
                    return -1;
            }
            if (name == NULL)
                continue;
            *name_end = 0;
            if (add(prefs, name, text, PREF_SET, count) != 0)
                return -1;
        } else {
            for (size_t i = 0; i < sizeof types / sizeof *types; i++) {
                if (length != strlen(types[i].name) || strncmp(tag, types[i].name, length) != 0)
                    continue;
                char *name_end = NULL, *value_end = NULL;
                char *name = attribute(tag, "name", &name_end);
                char *value = attribute(tag, "value", &value_end);
                if (name == NULL || value == NULL)
                    continue;
                *name_end = *value_end = 0;
                if (add(prefs, name, value, types[i].type, 0) != 0)
                    return -1;
            }
        }
#undef IS
    }
    return -1;
}

int prefs_load(prefs_t *prefs, const char *path)
{
    memset(prefs, 0, sizeof *prefs);
    prefs->text = read_text(path);
    if (prefs->text == NULL)
        return -1;
    if (parse(prefs) != 0) {
        fprintf(stderr, "seedlessds: %s is damaged, the defaults apply\n", path);
        prefs_free(prefs);
        return -1;
    }
    return 0;
}

void prefs_free(prefs_t *prefs)
{
    free(prefs->items);
    free(prefs->text);
    memset(prefs, 0, sizeof *prefs);
}

/* the last one, as in Android's map */
static const pref_t *find(const prefs_t *prefs, const char *name)
{
    for (size_t i = prefs->count; i-- > 0;)
        if (strcmp(prefs->items[i].name, name) == 0)
            return &prefs->items[i];
    return NULL;
}

int64_t prefs_long(const prefs_t *prefs, const char *name, int64_t fallback)
{
    const pref_t *pref = find(prefs, name);
    char *end;
    if (pref == NULL || (pref->type != PREF_INT && pref->type != PREF_LONG))
        return fallback;
    long long value = strtoll(pref->value, &end, 10);
    return end != pref->value && *end == 0 ? value : fallback;
}

int prefs_int(const prefs_t *prefs, const char *name, int fallback)
{
    int64_t value = prefs_long(prefs, name, fallback);
    return value >= INT_MIN && value <= INT_MAX ? (int)value : fallback;
}

float prefs_float(const prefs_t *prefs, const char *name, float fallback)
{
    const pref_t *pref = find(prefs, name);
    char *end;
    if (pref == NULL || (pref->type != PREF_FLOAT && pref->type != PREF_INT))
        return fallback;
    float value = strtof(pref->value, &end);
    return end != pref->value && *end == 0 && isfinite(value) ? value : fallback;
}

int prefs_boolean(const prefs_t *prefs, const char *name, int fallback)
{
    const pref_t *pref = find(prefs, name);
    if (pref == NULL || pref->type != PREF_BOOLEAN)
        return fallback;
    return strcmp(pref->value, "true") == 0 ? 1 : strcmp(pref->value, "false") == 0 ? 0 : fallback;
}

const char *prefs_string(const prefs_t *prefs, const char *name, const char *fallback)
{
    const pref_t *pref = find(prefs, name);
    return pref != NULL && pref->type == PREF_STRING ? pref->value : fallback;
}

/* --- names --- */

/* The next character of UTF-8 text as UTF-16; returns the units, 0 at the end. */
static size_t next_units(const char **text, uint16_t units[2])
{
    const uint8_t *in = (const uint8_t *)*text;
    uint32_t c = in[0];
    size_t more = c < 0x80 ? 0 : c >> 5 == 6 ? 1 : c >> 4 == 14 ? 2 : c >> 3 == 30 ? 3 : 0;

    if (c == 0)
        return 0;
    if (c >= 0x80)
        c = more ? c & (0x3fu >> more) : 0xfffd;
    for (size_t i = 1; i <= more; i++) {
        if ((in[i] & 0xc0) != 0x80) {
            c = 0xfffd;
            more = i - 1;
            break;
        }
        c = c << 6 | (in[i] & 0x3f);
    }
    *text += 1 + more;
    if (c < 0x10000) {
        units[0] = (uint16_t)c;
        return 1;
    }
    units[0] = (uint16_t)(0xd800 + ((c - 0x10000) >> 10));
    units[1] = (uint16_t)(0xdc00 + ((c - 0x10000) & 0x3ff));
    return 2;
}

int32_t java_hash(const char *text)
{
    uint32_t hash = 0;
    uint16_t units[2];
    size_t count;
    while ((count = next_units(&text, units)) != 0)
        for (size_t i = 0; i < count; i++)
            hash = hash * 31u + units[i];
    return (int32_t)hash;
}

/* --- DsSettings --- */

void settings_set_nickname(settings_t *settings, const char *name)
{
    uint16_t units[2];
    size_t count, used = 0;
    memset(settings->nickname, 0, sizeof settings->nickname);
    while ((count = next_units(&name, units)) != 0)
        for (size_t i = 0; i < count && used < NDS_NICKNAME_UNITS; i++)
            settings->nickname[used++] = units[i];
    settings->nickname_units = used;
}

/* Half of a character outside the first plane, which the app can cut off, is
 * left out. */
void settings_nickname(const settings_t *settings, char out[NICKNAME_BYTES])
{
    for (size_t i = 0; i < settings->nickname_units && i < NDS_NICKNAME_UNITS; i++) {
        uint32_t c = settings->nickname[i], low = i + 1 < settings->nickname_units ? settings->nickname[i + 1] : 0;
        if (c >= 0xd800 && c < 0xdc00 && low >= 0xdc00 && low < 0xe000) {
            c = 0x10000 + ((c - 0xd800) << 10) + (low - 0xdc00);
            i++;
        } else if (c >= 0xd800 && c < 0xe000) {
            continue;
        }
        out += put_utf8(out, c);
    }
    *out = 0;
}

void settings_defaults(settings_t *settings)
{
    memset(settings, 0, sizeof *settings);
#define INT(name, field, value) settings->field = value;
#define BOOLEAN(name, field, value) settings->field = value;
#define FLOAT(name, field, value) settings->field = value;
#define LONG(name, field, value) settings->field = value;
#define STRING(name, field, value) snprintf(settings->field, sizeof settings->field, "%s", value);
#define NICKNAME(name, field, value) settings_set_nickname(settings, value);
#include "settings_keys.h"
}

void settings_read(settings_t *settings, const prefs_t *prefs)
{
    settings_t *s = settings;
    const char *text;
#define INT(name, field, value) s->field = prefs_int(prefs, name, s->field);
#define BOOLEAN(name, field, value) s->field = prefs_boolean(prefs, name, s->field);
#define FLOAT(name, field, value) s->field = prefs_float(prefs, name, s->field);
#define LONG(name, field, value) s->field = prefs_long(prefs, name, s->field);
#define STRING(name, field, value) \
    text = prefs_string(prefs, name, NULL); \
    if (text != NULL) \
        snprintf(s->field, sizeof s->field, "%s", text);
#define NICKNAME(name, field, value) \
    text = prefs_string(prefs, name, NULL); \
    if (text != NULL) \
        settings_set_nickname(s, text);
#include "settings_keys.h"
    /* DsSettings.withFrameskip() */
    if (s->frameskip_type != 0)
        s->dynamic_resolution = 0;
}

uint64_t settings_pack(const settings_t *s, int fast_forward, unsigned threads)
{
    uint64_t bits = 0;
    bits |= (uint64_t)(s->frameskip_value & 15);
    bits |= (uint64_t)(s->frameskip_type == 0 ? 1 : s->frameskip_type == 1 ? 2 : 0) << 5;
    bits |= (uint64_t)(s->audio_latency & 3) << 8;
    bits |= (uint64_t)(s->fast_forward_speed & 15) << 12;
    bits |= (uint64_t)(threads & 15) << 16;
    bits |= (uint64_t)(s->autofire_speed & 7) << 32;
    bits |= (uint64_t)(s->microphone_level & 3) << 37;
    bits |= (uint64_t)(s->slot2 & 15) << 43;
    bits |= (uint64_t)(s->textures_16bit != 0) << 23;
    bits |= (uint64_t)(s->ignore_gamecard_limit != 0) << 24;
    bits |= (uint64_t)(s->backup_in_states != 0) << 25;
    bits |= (uint64_t)(s->microphone != 0) << 26;
    bits |= (uint64_t)(s->cheats != 0) << 27;
    bits |= (uint64_t)(s->threaded_3d != 0) << 28;
    bits |= (uint64_t)(fast_forward != 0) << 29;
    bits |= (uint64_t)(s->show_fps != 0) << 30;
    bits |= (uint64_t)(s->sound != 0) << 31;
    bits |= (uint64_t)(s->fix_main_screen != 0) << 35;
    bits |= (uint64_t)(s->auto_trim != 0) << 36;
    bits |= (uint64_t)(s->rtc_system_time != 0) << 39;
    bits |= (uint64_t)(s->disable_edge_marking != 0) << 40;
    bits |= (uint64_t)(s->hires_3d != 0) << 41;
    bits |= (uint64_t)(s->lua != 0) << 42;
    bits |= (uint64_t)(s->frameskip_safe != 0) << 47;
    bits |= (uint64_t)(s->preload_roms != 0) << 48;
    bits |= (uint64_t)(s->blend != 0) << 49;
    bits |= (uint64_t)(s->raw_sav != 0) << 50;
    return bits;
}

uint32_t settings_firmware(const settings_t *s)
{
    return ((uint32_t)s->language & 0xff) | ((uint32_t)s->color & 0xff) << 8
        | ((uint32_t)s->birthday_month & 0xff) << 16 | ((uint32_t)s->birthday_day & 0xff) << 24;
}

unsigned settings_autosave_seconds(const settings_t *s)
{
    return s->autosave_mode == 2 ? 300 : s->autosave_mode == 3 ? 900 : s->autosave_mode == 4 ? 1800 : 0;
}

unsigned settings_scale(const settings_t *s)
{
    static const unsigned scales[] = { 1, 2, 4, 8, 3, 5, 6, 7 };
    if (s->internal_resolution < 0 || s->internal_resolution >= (int)(sizeof scales / sizeof *scales))
        return 2;
    return scales[s->internal_resolution];
}

unsigned settings_threads(long processors)
{
    return processors >= 6 ? 8 : processors >= 5 ? 4 : processors >= 4 ? 3 : processors >= 2 ? 2 : 1;
}

/* --- KeyMap --- */

void keymap_read(keymap_t *map, const prefs_t *prefs)
{
    static const int defaults[DS_KEYS] = { 19, 20, 21, 22, 96, 97, 99, 100, 102, 103, 108, 109 };
    /* Of two DS keys with one key code the first of this order has it. */
    static const int order[DS_KEYS] = { 4, 5, 6, 7, 8, 9, 10, 11, 0, 1, 2, 3 };
    int profile = prefs_int(prefs, "_KeyMapId", 0);
    /* The app forgets the DS keys of an older file. */
    int current = prefs_int(prefs, "_KeyMapVer", 0) >= 2;
    char prefix[8] = "", name[24];

    profile = profile < 0 ? 0 : profile > 2 ? 2 : profile;
    if (profile != 0)
        snprintf(prefix, sizeof prefix, "p%d_", profile);
    for (int i = 0; i < DS_KEYS; i++)
        map->ds[i] = -1;
    for (int i = 0; i < SPECIAL_KEYS; i++)
        map->special[i] = -1;

    for (int i = 0; i < DS_KEYS; i++) {
        int key = order[i], code = defaults[key], used = 0;
        snprintf(name, sizeof name, "%sk_%d", prefix, key);
        if (current)
            code = prefs_int(prefs, name, code);
        for (int other = 0; other < DS_KEYS; other++)
            used |= map->ds[other] == code;
        if (code > 0 && !used)
            map->ds[key] = code;
    }
    for (int function = 1; function < SPECIAL_KEYS; function++) {
        int used = 0;
        snprintf(name, sizeof name, "%ss_%d", prefix, function);
        int code = prefs_int(prefs, name, -1);
        for (int other = 0; other < DS_KEYS; other++)
            used |= map->ds[other] == code;
        for (int other = 1; other < function; other++)
            used |= map->special[other] == code;
        if (code > 0 && !used)
            map->special[function] = code;
    }
}

/* --- all files --- */

static int load(prefs_t *prefs, const char *folder, const char *name)
{
    char path[PATH_MAX];
    if (snprintf(path, sizeof path, "%s/%s.xml", folder, name) >= (int)sizeof path) {
        memset(prefs, 0, sizeof *prefs);
        return -1;
    }
    return prefs_load(prefs, path);
}

void config_load(config_t *config, const char *folder, const char *game)
{
    char suffix[24] = "";
    prefs_t prefs;

    memset(config, 0, sizeof *config);
    snprintf(config->folder, sizeof config->folder, "%s", folder);

    load(&prefs, folder, "profiles");
    const char *profile = prefs_string(&prefs, "_current", "Default");
    if (*profile != 0 && strcmp(profile, "Default") != 0) {
        int32_t hash = java_hash(profile);
        snprintf(suffix, sizeof suffix, "__%d", (int)hash);
        snprintf(config->user_folder, sizeof config->user_folder, "p%d", (int)hash);
    }
    prefs_free(&prefs);

    settings_defaults(&config->global);
    snprintf(config->global_file, sizeof config->global_file, "seedless_config%s", suffix);
    load(&prefs, folder, config->global_file);
    config->fast_forward = prefs_boolean(&prefs, "_FfwdAtStart", 0);
    settings_read(&config->global, &prefs);
    prefs_free(&prefs);

    config->current = config->global;
    snprintf(config->game_file, sizeof config->game_file, "pg%s_%d", suffix, (int)java_hash(game));
    load(&prefs, folder, config->game_file);
    config->has_per_game = prefs_boolean(&prefs, "_HasPerGame", 0);
    if (config->has_per_game)
        settings_read(&config->current, &prefs);
    prefs_free(&prefs);

    config_load_layout(config);
    config_load_keys(config);
}

/* One of ControlLayout's places, which is `none` where the file has nothing */
static nudge_t read_place(const prefs_t *prefs, const char *layout, const char *screen, nudge_t none)
{
    char scale[32], x[32], y[32];

    snprintf(scale, sizeof scale, "%s%s_scale", layout, screen);
    snprintf(x, sizeof x, "%s%s_offx", layout, screen);
    snprintf(y, sizeof y, "%s%s_offy", layout, screen);
    return (nudge_t){ prefs_float(prefs, scale, none.scale), prefs_float(prefs, x, none.x), prefs_float(prefs, y, none.y) };
}

/* The places of the two screens in the layout that is set */
void config_load_layout(config_t *config)
{
    const char *layout = layout_places(config->current.layout);
    nudge_t none = { 1, 0, 0 };
    prefs_t prefs;

    load(&prefs, config->folder, "ctrl_layout");
    if (*layout == 0) /* an old file has one place for both */
        none = read_place(&prefs, "", "screen", none);
    config->top = read_place(&prefs, layout, "top", none);
    config->bottom = read_place(&prefs, layout, "bot", none);
    prefs_free(&prefs);
}

void config_load_keys(config_t *config)
{
    prefs_t prefs;

    load(&prefs, config->folder, "keymap");
    keymap_read(&config->keys, &prefs);
    prefs_free(&prefs);
}
