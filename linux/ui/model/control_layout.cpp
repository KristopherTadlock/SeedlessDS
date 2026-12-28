#include "control_layout.h"

const char *const control_ids[CONTROL_GROUPS] = { "dpad", "face", "lbtn", "rbtn", "startselect", "menu", "extra" };

static std::string path_in(const std::string &folder) { return folder + "/ctrl_layout.xml"; }

void ControlLayout::load(const std::string &folder)
{
    PrefsFile file;
    file.load(path_in(folder));
    *this = ControlLayout();
    for (int i = 0; i < CONTROL_GROUPS; i++) {
        const std::string id = control_ids[i];
        controls[i] = { file.get_float(id + "_x", 0), file.get_float(id + "_y", 0), file.get_float(id + "_s", 1) };
    }
    // an old file has one place for both screens
    const nudge_t both = { file.get_float("screen_scale", 1), file.get_float("screen_offx", 0),
                           file.get_float("screen_offy", 0) };
    top = { file.get_float("top_scale", both.scale), file.get_float("top_offx", both.x),
            file.get_float("top_offy", both.y) };
    bottom = { file.get_float("bot_scale", both.scale), file.get_float("bot_offx", both.x),
               file.get_float("bot_offy", both.y) };
    external_scale = file.get_float("ext_scale", 1);
    for (const std::string &id : file.get_set("hidden"))
        hidden.insert(id);
    background = file.get_string("background_uri", "");
}

bool ControlLayout::save(const std::string &folder) const
{
    PrefsFile file;
    file.load(path_in(folder));
    for (int i = 0; i < CONTROL_GROUPS; i++) {
        const std::string id = control_ids[i];
        file.put_float(id + "_x", controls[i].x);
        file.put_float(id + "_y", controls[i].y);
        file.put_float(id + "_s", controls[i].scale);
    }
    auto put = [&](const std::string &name, const nudge_t &place) {
        file.put_float(name + "_scale", place.scale);
        file.put_float(name + "_offx", place.x);
        file.put_float(name + "_offy", place.y);
    };
    put("top", top);
    put("bot", bottom);
    file.put_float("ext_scale", external_scale);
    file.put_set("hidden", { hidden.begin(), hidden.end() });
    put("screen", top); // for an old version, which has only this
    return file.save(path_in(folder));
}

bool ControlLayout::reset(const std::string &folder)
{
    *this = ControlLayout();
    return PrefsFile().save(path_in(folder));
}
