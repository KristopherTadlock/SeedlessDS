#include <algorithm>

#include <sys/stat.h>

#include "tests.h"

FakeCore core;

static size_t at(int index) { return static_cast<size_t>(index); }

extern "C" {
// What cheats_core.c looks at: no game is there, so it does nothing. The real
// program's test (run_screens.py) is for that file.
alignas(16) char frontend_state[4096];

int nds_snapshot_file(nds_t *, const char *path, void *top, void *bottom)
{
    core.pictures.push_back(path);
    std::fill_n(static_cast<uint16_t *>(top), 256 * 192, static_cast<uint16_t>(0x001f));
    std::fill_n(static_cast<uint16_t *>(bottom), 256 * 192, static_cast<uint16_t>(0));
    return core.picture_result;
}

int nds_state_saving(nds_t *) { return core.saving; }

int nds_cheat_count(nds_t *) { return static_cast<int>(core.cheats.size()); }
int nds_cheat_enabled(nds_t *, int i) { return core.cheats.at(at(i)).enabled; }
void nds_cheat_set_enabled(nds_t *, int i, int on) { core.cheats.at(at(i)).enabled = on != 0; }
const char *nds_cheat_name(nds_t *, int i) { core.names++; return core.cheats.at(at(i)).name.c_str(); }
const char *nds_cheat_note(nds_t *, int i) { return core.cheats.at(at(i)).note.c_str(); }
int nds_cheat_folder_id(nds_t *, int i) { return core.cheats.at(at(i)).folder; }
int nds_cheat_folder_count(nds_t *) { return static_cast<int>(core.folders.size()); }
const char *nds_cheat_folder_name(nds_t *, int i) { return core.folders.at(at(i)).name.c_str(); }
int nds_cheat_folder_multi_select(nds_t *, int i) { return !core.folders.at(at(i)).only_one; }
void nds_cheat_update(nds_t *, int) { core.updates++; }

int nds_cheat_custom_count(nds_t *) { return static_cast<int>(core.customs.size()); }
const char *nds_cheat_custom_name(nds_t *, int i) { return core.customs.at(at(i)).name.c_str(); }
int nds_cheat_custom_enabled(nds_t *, int i) { return core.customs.at(at(i)).enabled; }
void nds_cheat_set_custom_enabled(nds_t *, int i, int on) { core.customs.at(at(i)).enabled = on != 0; }
void nds_cheat_remove_custom(nds_t *, int i) { core.customs.erase(core.customs.begin() + i); }

const int32_t *nds_cheat_custom_data(nds_t *, int i, uint32_t *words)
{
    *words = static_cast<uint32_t>(core.customs.at(at(i)).codes.size());
    return core.customs[at(i)].codes.data();
}

int nds_cheat_find_custom(nds_t *, const int32_t *codes, uint32_t words)
{
    const std::vector<int32_t> wanted(codes, codes + words);
    for (size_t i = 0; i < core.customs.size(); i++)
        if (core.customs[i].codes == wanted)
            return static_cast<int>(i);
    return -1;
}

int nds_cheat_add_custom(nds_t *, const char *name, const int32_t *codes, uint32_t words, int enabled)
{
    if (core.add_result != 0)
        return core.add_result;
    core.customs.push_back({ name, std::vector<int32_t>(codes, codes + words), enabled != 0 });
    return 0;
}

// --- the app's files ---

const char *app_home(void) { return place.c_str(); }
const char *app_prefs_folder(void) { return prefs_place.empty() ? place.c_str() : prefs_place.c_str(); }

int app_state_path(int slot, char *path, size_t size)
{
    snprintf(path, size, "%s/savestates/%s_%d.dss", place.c_str(), app_game(), slot);
    return 0;
}

int app_state_exists(int slot)
{
    char path[4096];
    struct stat info;
    app_state_path(slot, path, sizeof path);
    return stat(path, &info) == 0;
}
}
