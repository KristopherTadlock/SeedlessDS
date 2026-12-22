#include <dirent.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "seedless.h"

/* EmuAssets: the core reads its data files from the folder where the user's
 * BIOS files and filters are, so each file is copied there once. */

static int join(char *path, size_t size, const char *folder, const char *name)
{
    int length = snprintf(path, size, "%s/%s", folder, name);
    return length >= 0 && (size_t)length < size ? 0 : -1;
}

/* A folder with everything in it; files that are there already stay. */
static int copy_folder(const char *from, const char *to)
{
    char source[PATH_MAX], target[PATH_MAX];
    struct dirent *entry;
    struct stat info;
    int result = 0;
    DIR *folder = opendir(from);

    if (folder == NULL || make_folders(to) != 0) {
        if (folder != NULL)
            closedir(folder);
        return -1;
    }
    while ((entry = readdir(folder)) != NULL) {
        if (entry->d_name[0] == '.')
            continue;
        if (join(source, sizeof source, from, entry->d_name) != 0 || join(target, sizeof target, to, entry->d_name) != 0
            || stat(source, &info) != 0) {
            result = -1;
        } else if (S_ISDIR(info.st_mode)) {
            result |= copy_folder(source, target);
        } else if (stat(target, &info) != 0) {
            result |= copy_file(source, target);
        }
    }
    closedir(folder);
    return result;
}

static int have_bios(const char *home, int processor, off_t size)
{
    static const char *const names[] = { "", "_replacement" };
    char path[PATH_MAX];
    struct stat info;

    for (int i = 0; i < 2; i++)
        if (snprintf(path, sizeof path, "%s/system/nds_bios_arm%d%s.bin", home, processor, names[i])
                < (int)sizeof path && stat(path, &info) == 0 && info.st_size >= size && access(path, R_OK) == 0)
            return 1;
    return 0;
}

int assets_install(const char *source, const char *home)
{
    static const char *const files[] = {
        "game_database.xml",
        "config/LC_default.dat",
        "system/nds_bios_arm7_replacement.bin",
        "system/nds_bios_arm9_replacement.bin",
    };
    static const char *const folders[] = { "config", "system", "savestates", "backup", "cheats", "user" };
    char from[PATH_MAX], to[PATH_MAX];
    struct stat have, want;

    for (size_t i = 0; i < sizeof folders / sizeof *folders; i++)
        if (join(to, sizeof to, home, folders[i]) != 0 || make_folders(to) != 0) {
            fprintf(stderr, "seedlessds: cannot make the folder %s\n", to);
            return -1;
        }
    for (size_t i = 0; i < sizeof files / sizeof *files; i++) {
        if (join(from, sizeof from, source, files[i]) != 0 || join(to, sizeof to, home, files[i]) != 0
            || stat(from, &want) != 0) {
            fprintf(stderr, "seedlessds: %s is missing\n", from);
            continue;
        }
        if (stat(to, &have) != 0 || have.st_size != want.st_size)
            copy_file(from, to);
    }
    if (join(from, sizeof from, source, "shaders") == 0 && join(to, sizeof to, home, "shaders") == 0
        && copy_folder(from, to) != 0)
        fprintf(stderr, "seedlessds: some filters are missing\n");

    /* The core ends the program without them. */
    if (!have_bios(home, 9, 4096) || !have_bios(home, 7, 16384)) {
        fprintf(stderr, "seedlessds: no BIOS files in %s/system\n", home);
        return -1;
    }
    return 0;
}
