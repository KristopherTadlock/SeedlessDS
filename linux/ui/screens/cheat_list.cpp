#include "cheat_list.h"

#include <cstdio>
#include <limits>

std::vector<CheatRow> cheat_database_rows(nds_t *core)
{
    const int folders = nds_cheat_folder_count(core), count = nds_cheat_count(core);
    // where the cheats of each folder begin; the last one is for the others
    std::vector<int> starts(static_cast<size_t>(folders) + 2);
    auto group_of = [&](int cheat) {
        const int folder = nds_cheat_folder_id(core, cheat);
        return static_cast<size_t>(folder < 0 || folder >= folders ? folders : folder);
    };
    for (int i = 0; i < count; i++)
        starts[group_of(i) + 1]++;
    for (size_t i = 1; i < starts.size(); i++)
        starts[i] += starts[i - 1];
    std::vector<int> order(static_cast<size_t>(count)), next = starts;
    for (int i = 0; i < count; i++)
        order[static_cast<size_t>(next[group_of(i)]++)] = i;

    std::vector<CheatRow> rows;
    rows.reserve(static_cast<size_t>(count) + static_cast<size_t>(folders) + 1);
    for (int folder = 0; folder <= folders; folder++) {
        const int from = starts[static_cast<size_t>(folder)], to = starts[static_cast<size_t>(folder) + 1];
        if (from == to)
            continue;
        rows.push_back({ folder < folders ? CheatRow::FOLDER : CheatRow::OTHERS, folder });
        for (int i = from; i < to; i++)
            rows.push_back({ CheatRow::DATABASE, order[static_cast<size_t>(i)] });
    }
    return rows;
}

std::vector<CheatRow> cheat_custom_rows(nds_t *core)
{
    std::vector<CheatRow> rows;
    for (int i = 0; i < nds_cheat_custom_count(core); i++)
        rows.push_back({ CheatRow::CUSTOM, i });
    rows.push_back({ CheatRow::ADD, -1 });
    return rows;
}

int cheats_active(nds_t *core)
{
    int active = 0;
    for (int i = 0, count = nds_cheat_count(core); i < count; i++)
        active += nds_cheat_enabled(core, i) != 0;
    for (int i = 0, count = nds_cheat_custom_count(core); i < count; i++)
        active += nds_cheat_custom_enabled(core, i) != 0;
    return active;
}

void cheat_switch(nds_t *core, int index, bool on)
{
    const int folder = nds_cheat_folder_id(core, index);
    if (on && folder >= 0 && folder < nds_cheat_folder_count(core) && !nds_cheat_folder_multi_select(core, folder))
        for (int i = 0, count = nds_cheat_count(core); i < count; i++)
            if (i != index && nds_cheat_folder_id(core, i) == folder && nds_cheat_enabled(core, i))
                nds_cheat_set_enabled(core, i, 0);
    nds_cheat_set_enabled(core, index, on);
}

// The length of a character, or how many bytes of a broken one belong
// together, as a negative number: Java puts one U+FFFD for them.
static int character(const unsigned char *at)
{
    const unsigned char first = at[0];
    if (first < 0x80)
        return 1;
    if (first < 0xc2 || first > 0xf4)
        return -1;
    const int length = first < 0xe0 ? 2 : first < 0xf0 ? 3 : 4;
    unsigned char low = 0x80, high = 0xbf;
    if (first == 0xe0)
        low = 0xa0;
    else if (first == 0xed)
        high = 0x9f;    // no surrogates
    else if (first == 0xf0)
        low = 0x90;
    else if (first == 0xf4)
        high = 0x8f;
    for (int i = 1; i < length; i++) {
        if (at[i] < low || at[i] > high)
            return -i;
        low = 0x80;
        high = 0xbf;
    }
    return length;
}

std::string cheat_text(const char *text)
{
    std::string out;
    if (text == nullptr)
        return out;
    for (const unsigned char *at = reinterpret_cast<const unsigned char *>(text); *at != 0;) {
        const int length = character(at);
        if (length > 0)
            out.append(reinterpret_cast<const char *>(at), static_cast<size_t>(length));
        else
            out += "\xef\xbf\xbd";
        at += length > 0 ? length : -length;
    }
    size_t from = 0, to = out.size();
    while (from < to && static_cast<unsigned char>(out[from]) <= ' ')
        from++;
    while (to > from && static_cast<unsigned char>(out[to - 1]) <= ' ')
        to--;
    return out.substr(from, to - from);
}

std::string upper_case(const std::string &text)
{
    std::string out = text;
    for (size_t i = 0; i < out.size(); i++) {
        const unsigned char c = static_cast<unsigned char>(out[i]);
        if (c >= 'a' && c <= 'z')
            out[i] = static_cast<char>(c - 32);
        else if (c == 0xc3 && i + 1 < out.size()) {
            const unsigned char next = static_cast<unsigned char>(out[++i]);
            if (next >= 0xa0 && next <= 0xbe && next != 0xb7)
                out[i] = static_cast<char>(next - 32);
        }
    }
    return out;
}

// --- codes ---

static std::vector<std::string> words_of(const std::string &text)
{
    std::vector<std::string> words;
    std::string word;
    for (char c : text + " ") {
        if (c == ' ' || (c >= '\t' && c <= '\r')) {
            if (!word.empty())
                words.push_back(word);
            word.clear();
        } else {
            word += c;
        }
    }
    return words;
}

// Long.valueOf(word, 16) of the letters and digits, cut to an int
static std::optional<int32_t> number_of(const std::string &word)
{
    uint64_t value = 0;
    bool any = false;
    for (char c : word) {
        int digit;
        if (c >= '0' && c <= '9')
            digit = c - '0';
        else if (c >= 'a' && c <= 'f')
            digit = c - 'a' + 10;
        else if (c >= 'A' && c <= 'F')
            digit = c - 'A' + 10;
        else if ((c >= 'g' && c <= 'z') || (c >= 'G' && c <= 'Z'))
            return std::nullopt;
        else
            continue;
        if (value > static_cast<uint64_t>(std::numeric_limits<int64_t>::max()) >> 4)
            return std::nullopt;
        value = value << 4 | static_cast<uint64_t>(digit);
        any = true;
    }
    if (!any)
        return std::nullopt;
    return static_cast<int32_t>(static_cast<uint32_t>(value));
}

std::optional<std::vector<int32_t>> parse_cheat(const std::string &text)
{
    const std::vector<std::string> words = words_of(text);
    if (words.empty() || words.size() % 2 != 0)
        return std::nullopt;
    std::vector<int32_t> codes;
    for (const std::string &word : words) {
        const std::optional<int32_t> number = number_of(word);
        if (!number)
            return std::nullopt;
        codes.push_back(*number);
    }
    return codes;
}

static std::string hex(int32_t code)
{
    char text[9];
    snprintf(text, sizeof text, "%08X", static_cast<uint32_t>(code));
    return text;
}

std::vector<std::string> cheat_lines(const int32_t *codes, uint32_t words)
{
    std::vector<std::string> lines;
    for (uint32_t i = 0; codes != nullptr && i < words; i += 2)
        lines.push_back(hex(codes[i]) + " " + hex(i + 1 < words ? codes[i + 1] : 0));
    return lines;
}

std::vector<std::string> split_cheat(const std::string &text)
{
    std::vector<std::string> lines;
    const std::vector<std::string> words = words_of(text);
    for (size_t i = 0; i < words.size(); i++) {
        const std::optional<int32_t> number = number_of(words[i]);
        const std::string word = number ? hex(*number) : words[i];
        if (i % 2 == 0)
            lines.push_back(word);
        else
            lines.back() += " " + word;
    }
    return lines;
}
