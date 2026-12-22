// KeyMap: which of Android's key codes presses which DS key or starts which
// function, in three profiles, in keymap.xml.
#pragma once

#include "prefs_file.h"

constexpr int KEYMAP_PROFILES = 3;
constexpr int NO_KEY = -1;

// The DS keys in the order in which the app lists them; of two with one key
// code the first has it.
extern const int keymap_order[DS_KEYS];

class KeyMap {
public:
    // Forgets the DS keys of a file older than version 2, as the app does.
    void load(const std::string &folder);
    // Every change is in memory until this.
    bool save() const;

    int profile() const;
    void set_profile(int profile);

    // What the file says, also for a code that something else has: a list of
    // the keys shows this, keymap_read() decides what a press does.
    int key(int ds_key) const;
    int special(int function) const;
    // The code leaves the other DS keys, which get their default back. A
    // function with the code keeps it but does not run: a DS key goes first.
    void set_key(int ds_key, int code);
    void clear_key(int ds_key);
    // The code leaves the other functions and the DS keys.
    void set_special(int function, int code);
    void clear_special(int function);

    std::string device(int profile) const;
    void set_device(int profile, const std::string &name);

private:
    std::string path_;
    PrefsFile file_;
    std::string key_name(int ds_key) const;
    std::string special_name(int function) const;
};

// KeyEvent.keyCodeToString() without KEYCODE_: "BUTTON_A" for 96. Empty for no
// key, for which the screens say STR_keymap_unassigned.
std::string key_code_name(int code);
