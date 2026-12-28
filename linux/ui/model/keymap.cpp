#include "keymap.h"

#include <algorithm>
#include <iterator>

static const int defaults[DS_KEYS] = { 19, 20, 21, 22, 96, 97, 99, 100, 102, 103, 108, 109 };
const int keymap_order[DS_KEYS] = { 4, 5, 6, 7, 8, 9, 10, 11, 0, 1, 2, 3 };
static constexpr int VERSION = 2;

static std::string name_of(int profile, char kind, int number)
{
    std::string name = profile == 0 ? "" : "p" + std::to_string(profile) + "_";
    return name + kind + "_" + std::to_string(number);
}

void KeyMap::load(const std::string &folder)
{
    path_ = folder + "/keymap.xml";
    file_.load(path_);
    if (file_.get_int("_KeyMapVer", 0) >= VERSION)
        return;
    for (int profile = 0; profile < KEYMAP_PROFILES; profile++)
        for (int key = 0; key < DS_KEYS; key++)
            file_.remove(name_of(profile, 'k', key));
    file_.put_int("_KeyMapVer", VERSION);
}

bool KeyMap::save() const { return file_.save(path_); }

int KeyMap::profile() const { return std::clamp(file_.get_int("_KeyMapId", 0), 0, KEYMAP_PROFILES - 1); }
void KeyMap::set_profile(int profile) { file_.put_int("_KeyMapId", std::clamp(profile, 0, KEYMAP_PROFILES - 1)); }

std::string KeyMap::key_name(int ds_key) const { return name_of(profile(), 'k', ds_key); }
std::string KeyMap::special_name(int function) const { return name_of(profile(), 's', function); }

int KeyMap::key(int ds_key) const { return file_.get_int(key_name(ds_key), defaults[ds_key]); }

int KeyMap::special(int function) const
{
    if (function != SPECIAL_PEN || file_.get_int(special_name(function), 0) != 0)
        return file_.get_int(special_name(function), NO_KEY);
    // the pointer has a key by default, as long as nothing else has it
    for (int key = 0; key < DS_KEYS; key++)
        if (this->key(key) == PEN_CODE)
            return NO_KEY;
    for (int other = 1; other < SPECIAL_PEN; other++)
        if (special(other) == PEN_CODE)
            return NO_KEY;
    return PEN_CODE;
}

void KeyMap::set_key(int ds_key, int code)
{
    // the app reads all of them before it changes one
    bool has[DS_KEYS];
    for (int other = 0; other < DS_KEYS; other++)
        has[other] = other != ds_key && key(other) == code;
    for (int other = 0; other < DS_KEYS; other++)
        if (has[other])
            file_.remove(key_name(other));
    file_.put_int(key_name(ds_key), code);
}

void KeyMap::clear_key(int ds_key) { file_.put_int(key_name(ds_key), NO_KEY); }

void KeyMap::set_special(int function, int code)
{
    for (int other = 1; other < SPECIAL_KEYS; other++)
        if (other != function && special(other) == code)
            file_.remove(special_name(other));
    bool has[DS_KEYS];
    for (int other = 0; other < DS_KEYS; other++)
        has[other] = key(other) == code;
    for (int other = 0; other < DS_KEYS; other++)
        if (has[other])
            file_.remove(key_name(other));
    file_.put_int(special_name(function), code);
}

void KeyMap::clear_special(int function)
{
    if (function == SPECIAL_PEN)
        file_.put_int(special_name(function), NO_KEY);
    else
        file_.remove(special_name(function));
}

std::string KeyMap::device(int profile) const
{
    return file_.get_string("p" + std::to_string(profile) + "_device", "");
}

void KeyMap::set_device(int profile, const std::string &name)
{
    file_.put_string("p" + std::to_string(profile) + "_device", name);
}

std::string key_code_name(int code)
{
    // the codes that input.c can send, from android/view/KeyEvent.java
    static const struct {
        int code;
        const char *name;
    } names[] = {
        { 4, "BACK" }, { 19, "DPAD_UP" }, { 20, "DPAD_DOWN" }, { 21, "DPAD_LEFT" }, { 22, "DPAD_RIGHT" },
        { 55, "COMMA" }, { 56, "PERIOD" }, { 57, "ALT_LEFT" }, { 58, "ALT_RIGHT" }, { 59, "SHIFT_LEFT" },
        { 60, "SHIFT_RIGHT" }, { 61, "TAB" }, { 62, "SPACE" }, { 66, "ENTER" }, { 67, "DEL" }, { 68, "GRAVE" },
        { 69, "MINUS" }, { 70, "EQUALS" }, { 71, "LEFT_BRACKET" }, { 72, "RIGHT_BRACKET" }, { 73, "BACKSLASH" },
        { 74, "SEMICOLON" }, { 75, "APOSTROPHE" }, { 76, "SLASH" }, { 92, "PAGE_UP" }, { 93, "PAGE_DOWN" },
        { 96, "BUTTON_A" }, { 97, "BUTTON_B" }, { 98, "BUTTON_C" }, { 99, "BUTTON_X" }, { 100, "BUTTON_Y" },
        { 101, "BUTTON_Z" }, { 102, "BUTTON_L1" }, { 103, "BUTTON_R1" }, { 104, "BUTTON_L2" }, { 105, "BUTTON_R2" },
        { 106, "BUTTON_THUMBL" }, { 107, "BUTTON_THUMBR" }, { 108, "BUTTON_START" }, { 109, "BUTTON_SELECT" },
        { 110, "BUTTON_MODE" }, { 111, "ESCAPE" }, { 112, "FORWARD_DEL" }, { 113, "CTRL_LEFT" },
        { 114, "CTRL_RIGHT" }, { 115, "CAPS_LOCK" }, { 122, "MOVE_HOME" }, { 123, "MOVE_END" }, { 124, "INSERT" },
    };
    if (code < 0)
        return "";
    if (code >= 7 && code <= 16)
        return std::to_string(code - 7);
    if (code >= 29 && code <= 54)
        return std::string(1, static_cast<char>('A' + code - 29));
    if (code >= 131 && code <= 142)
        return "F" + std::to_string(code - 130);
    const auto *name = std::find_if(std::begin(names), std::end(names), [&](const auto &n) { return n.code == code; });
    return name != std::end(names) ? name->name : std::to_string(code);
}
