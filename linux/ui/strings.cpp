#include "screen.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>

bool tr_is_chinese()
{
    // the order in which the C library looks; read each time for the tests
    for (const char *name : { "LC_ALL", "LC_MESSAGES", "LANG" }) {
        const char *value = getenv(name);
        if (value != nullptr && *value != 0)
            return strncmp(value, "zh", 2) == 0;
    }
    return false;
}

const char *tr(string_id_t id) { return strings_text + strings_places[tr_is_chinese()][id]; }

const char *tr_plural(plural_id_t id, long long count)
{
    bool chinese = tr_is_chinese(); // which has one form
    return strings_text + strings_plurals[chinese][id][chinese || count != 1];
}

std::string TextArgument::format(const std::string &flags, char conversion) const
{
    char out[64];
    if (kind_ == TEXT)
        return text_;
    if (conversion == 'f') {
        snprintf(out, sizeof out, ("%" + flags + "f").c_str(), kind_ == REAL ? real_ : static_cast<double>(number_));
        return out;
    }
    if (kind_ == REAL)
        snprintf(out, sizeof out, "%g", real_);
    else
        snprintf(out, sizeof out, ("%" + (conversion == 'd' ? flags : "") + "lld").c_str(), number_);
    return out;
}

std::string format_text(const char *text, const std::vector<TextArgument> &arguments)
{
    std::string out;
    size_t next = 0;
    for (const char *at = text; *at != 0; at++) {
        if (*at != '%') {
            out += *at;
            continue;
        }
        const char *end = at + 1;
        if (*end == '%') {
            out += '%';
            at = end;
            continue;
        }
        size_t number = 0, digits = strspn(end, "0123456789");
        if (digits > 0 && end[digits] == '$') {
            number = static_cast<size_t>(atoi(end));
            end += digits + 1;
        }
        size_t length = strspn(end, "0123456789.");
        std::string flags(end, length < 8 ? length : 0);
        end += length;
        size_t index = number > 0 ? number - 1 : next++;
        if ((*end == 'd' || *end == 's' || *end == 'f') && index < arguments.size()) {
            out += arguments[index].format(flags, *end);
            at = end;
        } else {
            out += '%'; // a text of the user's, say
        }
    }
    return out;
}
