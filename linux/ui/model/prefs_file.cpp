#include "prefs_file.h"

#include <cerrno>
#include <charconv>
#include <cmath>
#include <cstdio>
#include <cstring>

#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

std::string java_float(float value)
{
    char digits[48];
    if (value == 0)
        return std::signbit(value) ? "-0.0" : "0.0";
    if (!std::isfinite(value))
        return std::isnan(value) ? "NaN" : value > 0 ? "Infinity" : "-Infinity";

    // "d.ddde+xx", the fewest digits that give the number back
    auto end = std::to_chars(digits, digits + sizeof digits, std::fabs(value), std::chars_format::scientific).ptr;
    std::string number(digits, end);
    size_t mark = number.find('e');
    int exponent = std::stoi(number.substr(mark + 1));
    std::string all = number.substr(0, 1) + (mark > 2 ? number.substr(2, mark - 2) : "");

    std::string out = value < 0 ? "-" : "";
    if (std::fabs(value) >= 1e-3f && std::fabs(value) < 1e7f) {
        if (exponent < 0)
            return out + "0." + std::string(static_cast<size_t>(-exponent - 1), '0') + all;
        size_t whole = static_cast<size_t>(exponent) + 1;
        if (all.size() < whole + 1)
            all.append(whole + 1 - all.size(), '0');
        return out + all.substr(0, whole) + "." + all.substr(whole);
    }
    return out + all.substr(0, 1) + "." + (all.size() > 1 ? all.substr(1) : "0") + "E" + std::to_string(exponent);
}

static bool write_all(int file, const std::string &text)
{
    size_t done = 0;
    while (done < text.size()) {
        ssize_t count = write(file, text.data() + done, text.size() - done);
        if (count < 0 && errno == EINTR)
            continue;
        if (count <= 0)
            return false;
        done += static_cast<size_t>(count);
    }
    return true;
}

bool write_file(const std::string &path, const std::string &text, unsigned mode)
{
    const std::string temporary = path + ".new";
    const std::string folder = path.substr(0, path.rfind('/'));

    if (path.find('/') == std::string::npos || make_folders(folder.c_str()) != 0) {
        fprintf(stderr, "seedlessds: cannot make %s: %s\n", folder.c_str(), strerror(errno));
        return false;
    }
    // a file that is left from a loss of power may have another mode
    unlink(temporary.c_str());
    int file = open(temporary.c_str(), O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, mode);
    bool good = file >= 0 && write_all(file, text) && fsync(file) == 0;
    int problem = errno;
    if (file >= 0 && close(file) != 0 && good) {
        good = false;
        problem = errno;
    }
    if (good && rename(temporary.c_str(), path.c_str()) != 0) {
        good = false;
        problem = errno;
    }
    if (!good) {
        if (file >= 0)
            unlink(temporary.c_str());
        fprintf(stderr, "seedlessds: cannot write %s: %s\n", path.c_str(), strerror(problem));
        return false;
    }
    int place = open(folder.c_str(), O_RDONLY | O_DIRECTORY | O_CLOEXEC);
    if (place >= 0) {
        fsync(place);
        close(place);
    }
    return true;
}

bool PrefsFile::load(const std::string &path)
{
    prefs_t prefs;
    items_.clear();
    bool good = prefs_load(&prefs, path.c_str()) == 0;
    for (size_t i = 0; i < prefs.count; i++) {
        const pref_t &from = prefs.items[i];
        Item &item = put(from.name, from.type);
        if (from.type != PREF_SET) {
            item.text = from.value;
            continue;
        }
        const char *text = from.value;
        for (size_t n = 0; n < from.count; n++, text += strlen(text) + 1)
            item.set.emplace_back(text);
    }
    prefs_free(&prefs);
    return good;
}

static void escape(std::string &out, const std::string &text)
{
    for (char c : text) {
        switch (c) {
        case '"': out += "&quot;"; break;
        case '&': out += "&amp;"; break;
        case '<': out += "&lt;"; break;
        case '>': out += "&gt;"; break;
        default:
            if (static_cast<unsigned char>(c) < 32)
                out += "&#" + std::to_string(static_cast<int>(c)) + ";";
            else
                out += c;
        }
    }
}

std::string PrefsFile::text() const
{
    static const char *const tags[] = { "int", "long", "float", "boolean" };
    std::string out = "<?xml version='1.0' encoding='utf-8' standalone='yes' ?>\n";
    if (items_.empty())
        return out + "<map />\n";
    out += "<map>\n";
    for (const Item &item : items_) {
        const char *tag = item.type == PREF_STRING ? "string" : item.type == PREF_SET ? "set" : tags[item.type];
        out += std::string("    <") + tag + " name=\"";
        escape(out, item.name);
        out += '"';
        if (item.type == PREF_STRING) {
            out += '>';
            escape(out, item.text);
            out += "</string>\n";
        } else if (item.type != PREF_SET) {
            out += " value=\"";
            escape(out, item.text);
            out += "\" />\n";
        } else if (item.set.empty()) {
            out += " />\n";
        } else {
            out += ">\n";
            for (const std::string &text : item.set) {
                out += "        <string>";
                escape(out, text);
                out += "</string>\n";
            }
            out += "    </set>\n";
        }
    }
    return out + "</map>\n";
}

bool PrefsFile::save(const std::string &path) const
{
    return write_file(path, text());
}

const PrefsFile::Item *PrefsFile::find(const std::string &name) const
{
    for (const Item &item : items_)
        if (item.name == name)
            return &item;
    return nullptr;
}

// The getters go through prefs_t, so that both read a value the same way.
template <typename Get>
static auto read_item(const PrefsFile::Item *item, Get get)
{
    prefs_t prefs = {};
    pref_t pref = {};
    if (item != nullptr && item->type != PREF_SET) {
        pref = { item->name.c_str(), item->text.c_str(), item->type, 0 };
        prefs.items = &pref;
        prefs.count = 1;
    }
    return get(&prefs);
}

int PrefsFile::get_int(const std::string &name, int fallback) const
{
    return read_item(find(name), [&](const prefs_t *p) { return prefs_int(p, name.c_str(), fallback); });
}

float PrefsFile::get_float(const std::string &name, float fallback) const
{
    return read_item(find(name), [&](const prefs_t *p) { return prefs_float(p, name.c_str(), fallback); });
}

bool PrefsFile::get_boolean(const std::string &name, bool fallback) const
{
    return read_item(find(name), [&](const prefs_t *p) { return prefs_boolean(p, name.c_str(), fallback); }) != 0;
}

std::string PrefsFile::get_string(const std::string &name, const std::string &fallback) const
{
    const Item *item = find(name);
    return item != nullptr && item->type == PREF_STRING ? item->text : fallback;
}

std::vector<std::string> PrefsFile::get_set(const std::string &name) const
{
    const Item *item = find(name);
    return item != nullptr && item->type == PREF_SET ? item->set : std::vector<std::string>();
}

PrefsFile::Item &PrefsFile::put(const std::string &name, pref_type_t type)
{
    for (Item &item : items_) {
        if (item.name == name) {
            item.type = type;
            item.text.clear();
            item.set.clear();
            return item;
        }
    }
    items_.push_back({ name, type, "", {} });
    return items_.back();
}

void PrefsFile::put_int(const std::string &name, int value) { put(name, PREF_INT).text = std::to_string(value); }
void PrefsFile::put_long(const std::string &name, int64_t value) { put(name, PREF_LONG).text = std::to_string(value); }
void PrefsFile::put_float(const std::string &name, float value) { put(name, PREF_FLOAT).text = java_float(value); }
void PrefsFile::put_boolean(const std::string &name, bool value)
{
    put(name, PREF_BOOLEAN).text = value ? "true" : "false";
}
void PrefsFile::put_string(const std::string &name, const std::string &value) { put(name, PREF_STRING).text = value; }
void PrefsFile::put_set(const std::string &name, const std::vector<std::string> &value)
{
    put(name, PREF_SET).set = value;
}

void PrefsFile::remove(const std::string &name)
{
    for (size_t i = 0; i < items_.size(); i++) {
        if (items_[i].name == name) {
            items_.erase(items_.begin() + static_cast<std::ptrdiff_t>(i));
            return;
        }
    }
}

void PrefsFile::clear() { items_.clear(); }
