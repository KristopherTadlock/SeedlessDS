// Profiles: people who share the device, each with settings and saves of their
// own. The app changes them in its game list, which Linux does not have; the
// screens only need the names.
#pragma once

#include "prefs_file.h"

class Profiles {
public:
    static constexpr const char *DEFAULT = "Default";

    void load(const std::string &folder);
    bool save() const;

    std::string current() const;
    std::vector<std::string> list() const;  // Default first, then by name
    void create(const std::string &name);   // and makes it the current one
    void select(const std::string &name);
    void remove(const std::string &name);

    std::string suffix() const;         // of the settings files: "" or "__" and a number
    std::string user_folder() const;    // for its saves: "" or "p" and the number

private:
    std::string path_;
    PrefsFile file_;
};
