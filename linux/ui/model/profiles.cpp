#include "profiles.h"

#include <algorithm>
#include <tuple>

void Profiles::load(const std::string &folder)
{
    path_ = folder + "/profiles.xml";
    file_.load(path_);
}

bool Profiles::save() const { return file_.save(path_); }

std::string Profiles::current() const { return file_.get_string("_current", DEFAULT); }

// Letters outside ASCII sort by their bytes, where the app's order may differ.
static std::string lowercase(std::string text)
{
    for (char &c : text)
        if (c >= 'A' && c <= 'Z')
            c = static_cast<char>(c + 32);
    return text;
}

std::vector<std::string> Profiles::list() const
{
    std::vector<std::string> names = file_.get_set("_list");
    if (std::find(names.begin(), names.end(), DEFAULT) == names.end())
        names.emplace_back(DEFAULT);
    std::sort(names.begin(), names.end(), [](const std::string &a, const std::string &b) {
        return std::make_tuple(a != DEFAULT, lowercase(a), a) < std::make_tuple(b != DEFAULT, lowercase(b), b);
    });
    names.erase(std::unique(names.begin(), names.end()), names.end());
    return names;
}

void Profiles::create(const std::string &name)
{
    const char *blanks = " \t\r\n";
    size_t start = name.find_first_not_of(blanks);
    if (start == std::string::npos)
        return;
    std::string trimmed = name.substr(start, name.find_last_not_of(blanks) + 1 - start);
    std::vector<std::string> names = file_.get_set("_list");
    if (std::find(names.begin(), names.end(), trimmed) == names.end())
        names.push_back(trimmed);
    file_.put_set("_list", names);
    file_.put_string("_current", trimmed);
}

void Profiles::select(const std::string &name) { file_.put_string("_current", name); }

void Profiles::remove(const std::string &name)
{
    if (name == DEFAULT)
        return;
    std::vector<std::string> names = file_.get_set("_list");
    names.erase(std::remove(names.begin(), names.end(), name), names.end());
    file_.put_set("_list", names);
    file_.put_string("_current", current() == name ? DEFAULT : current());
}

std::string Profiles::suffix() const
{
    std::string name = current();
    return name == DEFAULT ? "" : "__" + std::to_string(java_hash(name.c_str()));
}

std::string Profiles::user_folder() const
{
    std::string name = current();
    return name == DEFAULT ? "" : "p" + std::to_string(java_hash(name.c_str()));
}
