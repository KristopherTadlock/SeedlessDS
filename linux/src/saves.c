#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>

#include "seedless.h"

/* Where saves are, as in SaveLocation: next to the game, in the app's own
 * folder or in a folder of the user's choice. A folder that is not there means
 * the app's own. A save or state that cannot be written where it is, on a card
 * that is read-only for example, is copied to the app's folder and goes on
 * there, until it can go back. */

enum { NEXT_TO_ROM, APP_STORAGE, CUSTOM_FOLDER };

#define SYSTEM_PREFIX "SeedlessDS/"
#define USER_PREFIX "User/"
#define TREE_PREFIX "content://com.android.externalstorage.documents/tree/"

static int join(char *path, size_t size, const char *folder, const char *name)
{
    int length = snprintf(path, size, "%s/%s", folder, name);
    return length >= 0 && (size_t)length < size ? 0 : -1;
}

/* --- files --- */

int make_folders(const char *path)
{
    char folder[PATH_MAX];
    struct stat info;

    if (snprintf(folder, sizeof folder, "%s", path) >= (int)sizeof folder)
        return -1;
    for (char *at = folder + 1; *at; at++) {
        if (*at != '/')
            continue;
        *at = 0;
        mkdir(folder, 0755);
        *at = '/';
    }
    mkdir(folder, 0755);
    return stat(folder, &info) == 0 && S_ISDIR(info.st_mode) ? 0 : -1;
}

static void sync_folder_of(const char *path)
{
    char folder[PATH_MAX];
    snprintf(folder, sizeof folder, "%s", path);
    char *slash = strrchr(folder, '/');
    if (slash == NULL)
        return;
    slash[slash == folder] = 0;
    int fd = open(folder, O_RDONLY | O_DIRECTORY | O_CLOEXEC);
    if (fd < 0)
        return;
    fsync(fd);
    close(fd);
}

int copy_file(const char *from, const char *to)
{
    char temporary[PATH_MAX], block[65536];
    int in = -1, out = -1, result = -1;
    ssize_t got = -1;

    if (snprintf(temporary, sizeof temporary, "%s.new", to) >= (int)sizeof temporary)
        return -1;
    in = open(from, O_RDONLY | O_CLOEXEC);
    if (in >= 0)
        out = open(temporary, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644);
    if (out >= 0) {
        while ((got = read(in, block, sizeof block)) > 0) {
            for (ssize_t done = 0, wrote; done < got; done += wrote) {
                wrote = write(out, block + done, (size_t)(got - done));
                if (wrote <= 0) {
                    got = -1;
                    break;
                }
            }
            if (got < 0)
                break;
        }
        if (got == 0 && fsync(out) == 0)
            result = 0;
        if (close(out) != 0)
            result = -1;
        if (result == 0)
            result = rename(temporary, to);
        if (result == 0) {
            sync_folder_of(to);
        } else {
            fprintf(stderr, "seedlessds: cannot copy %s to %s: %s\n", from, to, strerror(errno));
            unlink(temporary);
        }
    }
    if (in >= 0)
        close(in);
    return result;
}

static off_t file_size(const char *path)
{
    struct stat info;
    return stat(path, &info) == 0 && S_ISREG(info.st_mode) ? info.st_size : -1;
}

/* --- cards --- */

/* The folder a card is mounted in is there without the card too, and a save
 * in it would be hidden by the card later. */
static int is_mount(const char *folder)
{
    struct stat inside, outside;
    char parent[PATH_MAX];
    if (join(parent, sizeof parent, folder, "..") != 0)
        return 0;
    return stat(folder, &inside) == 0 && stat(parent, &outside) == 0 && inside.st_dev != outside.st_dev;
}

int (*saves_is_mounted)(const char *folder) = is_mount;

/* A string of a JSON text at `text`, which is its opening quote. Returns what
 * follows, NULL when the text is damaged. Escapes stay as they are: the names
 * looked for have none. */
static const char *json_string(const char *text, const char **start, size_t *length)
{
    *start = ++text;
    for (; *text != '"'; text++) {
        if (*text == '\\')
            text++;
        if (*text == 0)
            return NULL;
    }
    *length = (size_t)(text - *start);
    return text + 1;
}

/* Thimsy keeps the ids a card had on other devices in its card.json:
 * {"version": 1, "aliases": [{"id": "..."}]} */
static int has_alias(const char *json, const char *id)
{
    const char *text = json, *word, *aliases = NULL;
    size_t length;
    int depth = 0, version = 0, found = 0;

    while (text != NULL && *text) {
        if (*text == '"') {
            text = json_string(text, &word, &length);
            if (text == NULL)
                return 0;
            text += strspn(text, " \t\r\n");
            if (*text != ':')
                continue;
            text += 1 + strspn(text + 1, " \t\r\n");
            if (depth == 1 && length == 7 && strncmp(word, "version", 7) == 0)
                version = atoi(text);
            if (depth == 1 && length == 7 && strncmp(word, "aliases", 7) == 0 && *text == '[')
                aliases = text;
            if (aliases != NULL && depth == 3 && length == 2 && strncmp(word, "id", 2) == 0 && *text == '"') {
                text = json_string(text, &word, &length);
                found |= text != NULL && length == strlen(id) && strncasecmp(word, id, length) == 0;
            }
            continue;
        }
        if (*text == '{' || *text == '[') {
            depth++;
        } else if (*text == '}' || *text == ']') {
            depth--;
            if (depth == 1)
                aliases = NULL;
        }
        text++;
    }
    return text != NULL && version == 1 && found;
}

/* The folder of the card `id`, by its name or an earlier one of it. */
static int find_card(const char *storage, const char *id, char *path, size_t size)
{
    char file[PATH_MAX], json[16384];
    struct dirent *entry;
    int found = 0;

    if (join(path, size, storage, id) != 0)
        return -1;
    if (saves_is_mounted(path))
        return 0;
    DIR *cards = opendir(storage);
    if (cards == NULL)
        return -1;
    while (!found && (entry = readdir(cards)) != NULL) {
        if (entry->d_name[0] == '.' || join(path, size, storage, entry->d_name) != 0 || !saves_is_mounted(path)
            || join(file, sizeof file, path, "emulator_config/card.json") != 0)
            continue;
        FILE *card = fopen(file, "rb");
        if (card == NULL)
            continue;
        size_t length = fread(json, 1, sizeof json - 1, card);
        fclose(card);
        json[length] = 0;
        found = has_alias(json, id);
    }
    closedir(cards);
    return found ? 0 : -1;
}

/* --- the custom folder --- */

static int hex(char c)
{
    if (c >= '0' && c <= '9')
        return c - '0';
    c |= 32;
    return c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1;
}

/* No control characters and no part that leaves its folder. */
static int is_plain(const char *path)
{
    for (const char *c = path; *c; c++)
        if ((unsigned char)*c < 0x20 || *c == 0x7f)
            return 0;
    while (*path) {
        size_t length = strcspn(path, "/");
        if (length != 0 && strspn(path, ". \t") >= length)
            return 0;
        path += length;
        path += *path == '/';
    }
    return 1;
}

int saves_folder(const char *address, const char *storage, char *path, size_t size)
{
    char id[PATH_MAX], name[NAME_MAX + 1], card[PATH_MAX];
    const char *rest;
    size_t length = 0;

    if (strncmp(address, TREE_PREFIX, sizeof TREE_PREFIX - 1) == 0) {
        for (const char *in = address + sizeof TREE_PREFIX - 1; *in && *in != '/'; in++) {
            char c = *in;
            if (c == '%') {
                int high = hex(in[1]), low = high < 0 ? -1 : hex(in[2]);
                if (low < 0)
                    return -1;
                c = (char)(high << 4 | low);
                in += 2;
            }
            if (c == 0 || length + 1 >= sizeof id)
                return -1;
            id[length++] = c;
        }
        id[length] = 0;
        rest = strchr(id, ':');
        if (rest == NULL || rest == id)
            return -1;
        length = (size_t)(rest - id);
        rest++;
        if (memchr(id, '/', length) != NULL || length >= sizeof name)
            return -1;
        memcpy(name, id, length);
        name[length] = 0;
    } else if (address[0] == '/') {
        size_t root = strlen(storage);
        if (snprintf(id, sizeof id, "%s", address) >= (int)sizeof id || !is_plain(id))
            return -1;
        if (strncmp(id, storage, root) != 0 || id[root] != '/')
            return snprintf(path, size, "%s", id) < (int)size ? 0 : -1;
        rest = id + root + strspn(id + root, "/");
        length = strcspn(rest, "/");
        if (length == 0 || length >= sizeof name)
            return -1;
        memcpy(name, rest, length);
        name[length] = 0;
        rest += length;
        if (strcmp(name, "emulated") == 0)
            return snprintf(path, size, "%s", id) < (int)size ? 0 : -1;
    } else {
        return -1;
    }
    if (!is_plain(name) || !is_plain(rest))
        return -1;
    rest += strspn(rest, "/");

    if (strcmp(name, "primary") == 0) {
        if (join(card, sizeof card, storage, "emulated/0") != 0)
            return -1;
    } else if (find_card(storage, name, card, sizeof card) != 0) {
        fprintf(stderr, "seedlessds: the card %s of the save folder is not here\n", name);
        return -1;
    }
    if (*rest == 0)
        return snprintf(path, size, "%s", card) < (int)size ? 0 : -1;
    return join(path, size, card, rest);
}

/* --- the folders of a game --- */

static int is_folder(const char *path)
{
    struct stat info;
    return stat(path, &info) == 0 && S_ISDIR(info.st_mode);
}

int saves_init(saves_t *saves, const char *home, const char *storage, const char *rom, const config_t *config)
{
    char folder[PATH_MAX];
    const settings_t *settings = &config->global; /* never a game's own */

    memset(saves, 0, sizeof *saves);
    if (snprintf(saves->home, sizeof saves->home, "%s", home) >= (int)sizeof saves->home
        || snprintf(saves->internal, sizeof saves->internal, "%s/user%s%s", home,
                    *config->user_folder ? "/" : "", config->user_folder) >= (int)sizeof saves->internal)
        return -1;

    if (settings->save_location == APP_STORAGE)
        return 0;
    if (settings->save_location == CUSTOM_FOLDER) {
        if (saves_folder(settings->save_folder, storage, folder, sizeof folder) != 0)
            folder[0] = 0;
    } else {
        const char *slash = strrchr(rom, '/');
        snprintf(folder, sizeof folder, "%.*s", slash == NULL ? 1 : slash == rom ? 1 : (int)(slash - rom),
                 slash == NULL ? "." : rom);
    }
    if (folder[0] == 0 || !is_folder(folder)) {
        fprintf(stderr, "seedlessds: there is no save folder %s, using %s\n", folder, saves->internal);
        return 0;
    }
    if (*config->user_folder) {
        if (join(saves->target, sizeof saves->target, folder, config->user_folder) != 0)
            saves->target[0] = 0;
        else if (mkdir(saves->target, 0755) != 0 && !is_folder(saves->target))
            saves->target[0] = 0;
    } else {
        snprintf(saves->target, sizeof saves->target, "%s", folder);
    }
    if (saves->target[0] == 0 || access(saves->target, W_OK | X_OK) != 0)
        fprintf(stderr, "seedlessds: cannot write to the save folder %s, using %s\n", folder, saves->internal);
    return 0;
}

/* A copy of the app's that goes on from a file elsewhere has a note beside it
 * that says what that file was: its size and a hash. While the file still is
 * the same, the copy is newer. */
#define NOTE_BYTES 48

static int describe(const char *path, char text[NOTE_BYTES])
{
    uint8_t block[65536];
    uint64_t hash = UINT64_C(0xCBF29CE484222325), size = 0;
    ssize_t got;
    int fd = open(path, O_RDONLY | O_CLOEXEC);

    if (fd < 0)
        return -1;
    while ((got = read(fd, block, sizeof block)) > 0) {
        for (ssize_t i = 0; i < got; i++)
            hash = (hash ^ block[i]) * UINT64_C(0x100000001B3);
        size += (uint64_t)got;
    }
    close(fd);
    if (got < 0)
        return -1;
    snprintf(text, NOTE_BYTES, "%llu %016llx\n", (unsigned long long)size, (unsigned long long)hash);
    return 0;
}

static int beside(char *path, const char *file, const char *ending)
{
    return snprintf(path, PATH_MAX, "%s%s", file, ending) < PATH_MAX ? 0 : -1;
}

static int has_note(const char *copy)
{
    char note[PATH_MAX];
    return beside(note, copy, ".from") == 0 && access(note, F_OK) == 0;
}

static int goes_on_from(const char *copy, const char *path)
{
    char note[PATH_MAX], have[NOTE_BYTES] = "", want[NOTE_BYTES];

    if (!has_note(copy) || beside(note, copy, ".from") != 0)
        return 0;
    int fd = open(note, O_RDONLY | O_CLOEXEC);
    if (fd < 0)
        return 0;
    ssize_t length = read(fd, have, sizeof have - 1);
    close(fd);
    return length > 0 && describe(path, want) == 0 && strcmp(have, want) == 0;
}

static void write_note(const char *copy, const char *path)
{
    char note[PATH_MAX], text[NOTE_BYTES];

    if (beside(note, copy, ".from") != 0 || describe(path, text) != 0)
        return;
    int fd = open(note, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644);
    if (fd < 0)
        return;
    int good = write(fd, text, strlen(text)) == (ssize_t)strlen(text) && fsync(fd) == 0;
    if (close(fd) != 0 || !good)
        unlink(note);
    sync_folder_of(note);
}

/* The app's file makes room for another one, but stays as NAME.old. */
static int set_aside(const char *own)
{
    char old[PATH_MAX], note[PATH_MAX];

    if (beside(old, own, ".old") != 0 || beside(note, own, ".from") != 0 || rename(own, old) != 0)
        return -1;
    unlink(note);
    fprintf(stderr, "seedlessds: another save or state is newer than %s, which is %s now\n", own, old);
    return 0;
}

/* Lets the app's folder go on with the file at `path`. */
static void take_copy(const char *path, const char *own)
{
    char parent[PATH_MAX], old[PATH_MAX];
    int had = file_size(own) > 0;

    if (had && goes_on_from(own, path))
        return;
    fprintf(stderr, "seedlessds: cannot write to %s, using %s\n", path, own);
    snprintf(parent, sizeof parent, "%.*s", (int)(strrchr(own, '/') - own), own);
    if (make_folders(parent) != 0 || (had && set_aside(own) != 0))
        return;
    if (copy_file(path, own) == 0)
        write_note(own, path);
    else if (had && beside(old, own, ".old") == 0)
        rename(old, own);
}

/* The path of a file that the target folder has, or that is to be written
 * there. An app's own file that the target lacks, or that goes on from the
 * target's, is copied there first. Returns -1 when the app's folder is the
 * place for now. */
static int place(const saves_t *saves, const char *name, const char *internal, char *path, size_t size)
{
    char note[PATH_MAX];
    const char *file = strchr(name, '/') + 1;

    if (join(path, size, saves->target, file) != 0)
        return -1;
    off_t there = file_size(path), own = file_size(internal);
    /* A state is written under another name in the folder first. */
    if (access(saves->target, W_OK | X_OK) != 0 || (there >= 0 && access(path, R_OK | W_OK) != 0)) {
        if (there > 0)
            take_copy(path, internal);
        return -1;
    }
    if (own <= 0)
        return 0;
    if (there <= 0)
        return copy_file(internal, path);
    if (!has_note(internal))
        return 0;
    if (!goes_on_from(internal, path)) {
        set_aside(internal);
        return 0;
    }
    if (copy_file(internal, path) != 0)
        return -1;
    fprintf(stderr, "seedlessds: %s is up to date again\n", path);
    unlink(internal);
    if (beside(note, internal, ".from") == 0)
        unlink(note);
    return 0;
}

int saves_resolve(void *user, const char *name, char *path, size_t size)
{
    const saves_t *saves = user;
    char internal[PATH_MAX];

    if (strncmp(name, SYSTEM_PREFIX, sizeof SYSTEM_PREFIX - 1) == 0)
        return join(path, size, saves->home, name + sizeof SYSTEM_PREFIX - 1);
    if (strncmp(name, USER_PREFIX, sizeof USER_PREFIX - 1) != 0)
        return -1;
    name += sizeof USER_PREFIX - 1;
    if (join(internal, sizeof internal, saves->internal, name) != 0)
        return -1;

    const char *slash = strchr(name, '/');
    int saved = strncmp(name, "backup/", 7) == 0 || strncmp(name, "savestates/", 11) == 0;
    if (saved && saves->target[0] && slash[1] != 0 && strchr(slash + 1, '/') == NULL
        && place(saves, name, internal, path, size) == 0)
        return 0;
    return snprintf(path, size, "%s", internal) < (int)size ? 0 : -1;
}

void saves_sync(const saves_t *saves, const char *game, int raw_sav)
{
    char name[PATH_MAX], path[PATH_MAX];

    if (snprintf(name, sizeof name, USER_PREFIX "backup/%s%s", game, raw_sav ? ".sav" : ".dsv") >= (int)sizeof name
        || saves_resolve((void *)saves, name, path, sizeof path) != 0)
        return;
    int fd = open(path, O_RDONLY | O_CLOEXEC);
    if (fd < 0)
        return;
    if (fsync(fd) != 0)
        fprintf(stderr, "seedlessds: cannot write %s: %s\n", path, strerror(errno));
    close(fd);
    sync_folder_of(path);
}
