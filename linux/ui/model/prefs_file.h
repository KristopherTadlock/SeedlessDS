// Android's shared_prefs files, to change them and write them again. Reading a
// setting needs only prefs_t of ../../src/seedless.h.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "seedless.h"

// Floats as Java's Float.toString() writes them.
std::string java_float(float value);

// The whole file or the old one: a temporary file that is renamed. Makes the
// folder. Returns false, with a message in the log, when it does not work.
bool write_file(const std::string &path, const std::string &text, unsigned mode = 0644);

class PrefsFile {
public:
    struct Item {
        std::string name;
        pref_type_t type;
        std::string text;               // as it is in the file, without entities
        std::vector<std::string> set;
    };

    // Replaces what is here. A missing or damaged file leaves it empty and
    // returns false, as in the app: the next save() writes a new one.
    bool load(const std::string &path);
    // The same XML as Android's serializer, with the values in the order of the
    // file and new ones behind them. (Android's order is that of a hash map.)
    std::string text() const;
    bool save(const std::string &path) const;

    const Item *find(const std::string &name) const;
    // A value of another type counts as missing.
    int get_int(const std::string &name, int fallback) const;
    float get_float(const std::string &name, float fallback) const;
    bool get_boolean(const std::string &name, bool fallback) const;
    std::string get_string(const std::string &name, const std::string &fallback) const;
    std::vector<std::string> get_set(const std::string &name) const;

    void put_int(const std::string &name, int value);
    void put_long(const std::string &name, int64_t value);
    void put_float(const std::string &name, float value);
    void put_boolean(const std::string &name, bool value);
    void put_string(const std::string &name, const std::string &value);
    void put_set(const std::string &name, const std::vector<std::string> &value);
    void remove(const std::string &name);
    void clear();

private:
    std::vector<Item> items_;
    Item &put(const std::string &name, pref_type_t type);
};
