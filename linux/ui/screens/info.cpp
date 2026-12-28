// The screens that only show something: the known controllers, the BIOS files,
// the help and the licences.
#include <algorithm>
#include <fstream>
#include <sstream>

#include <dirent.h>
#include <sys/stat.h>

#include "app_api.h"
#include "cheat_list.h"
#include "parts.h"
#include "screens.h"

std::string licenses_folder = SEEDLESS_DATA_DIR "/licenses";

namespace {

constexpr float SIDE = 18;

float heading_height() { return dp(20 + 4) + line_height(10.5f, Face::BOLD); }
void draw_heading(const Box &box, string_id_t text)
{
    draw_text(box.x + dp(SIDE), box.y + dp(20), upper_case(tr(text)), 10.5f, color::GREEN, Face::BOLD,
              box.w - dp(SIDE * 2));
}

// --- the keys of known controllers: MappingInfoScreen ---

struct Mapping {
    string_id_t title;
    std::vector<std::pair<string_id_t, string_id_t>> rows;
};
// The four letters are those that a button really has here. The first controller
// has them where Nintendo does, as the menus; the others have the lower button's
// "A" or cross, which goes back in the menus.
const Mapping mappings[] = {
    { STR_mappinginfoscreen_generic_controller, {
        { STR_mappinginfoscreen_d_pad, STR_mappinginfoscreen_d_pad_navigate_menus },
        { STR_mappinginfoscreen_left_stick, STR_mappinginfoscreen_d_pad_navigate_menus },
        { STR_button_y, STR_button_x },
        { STR_button_x, STR_button_y },
        { STR_button_b, STR_mappinginfoscreen_a_cancel_in_menus },
        { STR_button_a, STR_mappinginfoscreen_b_confirm_in_menus },
        { STR_common_play, STR_common_start_2 },
        { STR_common_back, STR_mappinginfoscreen_open_menu },
        { STR_mappinginfoscreen_l1, STR_mappinginfoscreen_l_trigger },
        { STR_mappinginfoscreen_r1, STR_mappinginfoscreen_r_trigger },
        { STR_mappinginfoscreen_l3, STR_common_swap_screens },
        { STR_mappinginfoscreen_r3, STR_common_cycle_layouts }, // the app says that it swaps two
    } },
    { STR_mappinginfoscreen_moga_pocket, {
        { STR_mappinginfoscreen_left_stick, STR_mappinginfoscreen_d_pad_navigate_menus },
        { STR_button_y, STR_button_y },
        { STR_button_x, STR_button_x },
        { STR_button_b, STR_mappinginfoscreen_b_confirm },
        { STR_button_a, STR_mappinginfoscreen_a_cancel },
        { STR_button_l, STR_button_l },
        { STR_button_r, STR_button_r },
        { STR_common_start_2, STR_common_start_2 },
        { STR_common_select_2, STR_mappinginfoscreen_open_menu },
        { STR_mappinginfoscreen_select_l, STR_common_quick_load_2 },
        { STR_mappinginfoscreen_select_r, STR_common_quick_save_2 },
        { STR_mappinginfoscreen_select_x, STR_common_fast_forward_2 },
        { STR_mappinginfoscreen_select_y, STR_common_swap_screens },
    } },
    { STR_mappinginfoscreen_moga_pro, {
        { STR_mappinginfoscreen_d_pad, STR_mappinginfoscreen_d_pad_navigate_menus },
        { STR_mappinginfoscreen_left_stick, STR_mappinginfoscreen_d_pad_navigate_menus },
        { STR_button_y, STR_button_y },
        { STR_button_x, STR_button_x },
        { STR_button_b, STR_mappinginfoscreen_b_confirm },
        { STR_button_a, STR_mappinginfoscreen_a_cancel },
        { STR_mappinginfoscreen_l2, STR_button_l },
        { STR_mappinginfoscreen_r2, STR_button_r },
        { STR_common_start_2, STR_common_start_2 },
        { STR_common_select_2, STR_common_select_2 },
        { STR_mappinginfoscreen_l3, STR_mappinginfoscreen_open_menu },
        { STR_mappinginfoscreen_r3_l1, STR_common_quick_load_2 },
        { STR_mappinginfoscreen_r3_r1, STR_common_quick_save_2 },
        { STR_mappinginfoscreen_l1, STR_common_swap_screens },
        { STR_mappinginfoscreen_r1, STR_common_fast_forward_2 },
    } },
    { STR_mappinginfoscreen_nvidia_shield, {
        { STR_mappinginfoscreen_d_pad, STR_mappinginfoscreen_d_pad_navigate_menus },
        { STR_mappinginfoscreen_left_stick, STR_mappinginfoscreen_d_pad_navigate_menus },
        { STR_button_y, STR_button_y },
        { STR_button_x, STR_button_x },
        { STR_button_b, STR_mappinginfoscreen_b_confirm },
        { STR_button_a, STR_mappinginfoscreen_a_cancel },
        { STR_common_play, STR_common_start_2 },
        { STR_common_back, STR_mappinginfoscreen_open_menu },
        { STR_mappinginfoscreen_l1, STR_mappinginfoscreen_touch_pointer },
        { STR_mappinginfoscreen_r1, STR_common_fast_forward_2 },
        { STR_mappinginfoscreen_l2, STR_button_l },
        { STR_mappinginfoscreen_r2, STR_button_r },
        { STR_mappinginfoscreen_l3, STR_common_swap_screens },
        { STR_mappinginfoscreen_r3, STR_common_swap_layouts_1_2 },
    } },
    { STR_mappinginfoscreen_xperia_play, {
        { STR_mappinginfoscreen_d_pad, STR_mappinginfoscreen_d_pad_navigate_menus },
        { STR_common_select_2, STR_common_select_2 },
        { STR_common_start_2, STR_common_start_2 },
        { STR_mappinginfoscreen_triangle, STR_button_y },
        { STR_mappinginfoscreen_square, STR_button_x },
        { STR_mappinginfoscreen_circle, STR_mappinginfoscreen_b_confirm },
        { STR_button_x, STR_mappinginfoscreen_a_cancel },
        { STR_button_l, STR_button_l },
        { STR_button_r, STR_button_r },
        { STR_mappinginfoscreen_menu, STR_mappinginfoscreen_open_menu },
    } },
};
constexpr int MAPPINGS = static_cast<int>(std::size(mappings));

class MappingInfoScreen : public ReadingScreen {
protected:
    std::string title() const override { return tr(STR_mappinginfoscreen_controller_mapping); }
    std::string subtitle() const override { return tr(STR_mappinginfoscreen_read_only_known_controllers); }
    int count() const override { return FIRST + static_cast<int>(mappings[tab_].rows.size()); }

    Box head(const Box &place) override
    {
        std::vector<std::string> names;
        for (const Mapping &mapping : mappings)
            names.push_back(tr(mapping.title));
        const float high = dp(36);
        const int touched = draw_tabs({ place.x, place.y, place.w, high }, names, tab_);
        if (touched >= 0)
            choose(touched);
        return { place.x, place.y + high + dp(1), place.w, place.h - high - dp(1) };
    }

    void tab(int direction) override { choose(std::clamp(tab_ + direction, 0, MAPPINGS - 1)); }

    float row_height(int row, float width) const override
    {
        if (row == CARD)
            return dp(14 + 62 + 6);
        if (row == HEADING)
            return heading_height();
        const float room = width - dp(SIDE * 2 + 10);
        const auto [button, function] = texts(row);
        return std::max(draw_paragraph(0, 0, room * LEFT, button, 13.5f, 0),
                        draw_paragraph(0, 0, room * (1 - LEFT), function, 12, 0)) + dp(row == NAMES ? 16 : 20);
    }

    void draw_row(int row, const Box &place) const override
    {
        if (row == CARD) {
            const Box box = { place.x + dp(SIDE), place.y + dp(14), place.w - dp(SIDE * 2), dp(62) };
            fill(box.x, box.y, box.w, box.h, color::SURFACE, 12);
            draw_badge(Symbol::GAMEPAD, box.x + dp(12), box.y + dp(11), 40, color::GREEN);
            const float x = box.x + dp(12 + 40 + 12), room = box.x + box.w - dp(12) - x;
            draw_text(x, box.y + dp(13), tr(mappings[tab_].title), 14.5f, color::TEXT, Face::BOLD, room, 0.8f);
            draw_text(x, box.y + dp(14) + line_height(14.5f, Face::BOLD),
                      tr(STR_mappinginfoscreen_default_mapping_for_this_controller), 11.5f, color::TEXT2, Face::TEXT, room,
                      0.7f);
            return;
        }
        if (row == HEADING) {
            draw_heading(place, STR_mappinginfoscreen_button_assignment);
            return;
        }
        const bool names = row == NAMES;
        const float x = place.x + dp(SIDE), room = place.w - dp(SIDE * 2 + 10);
        const auto [button, function] = texts(row);
        const float left = draw_paragraph(0, 0, room * LEFT, button, 13.5f, 0);
        const float right = draw_paragraph(0, 0, room * (1 - LEFT), function, 12, 0);
        draw_paragraph(x, place.y + (place.h - left) / 2, room * LEFT, button, 13.5f, names ? color::GREEN : color::TEXT);
        draw_paragraph(x + room * LEFT + dp(10), place.y + (place.h - right) / 2, room * (1 - LEFT), function, 12,
                       names ? color::GREEN : color::TEXT2);
        fill(x, place.y + place.h - 1, place.w - dp(SIDE * 2), 1, color::LINE);
    }

private:
    enum { CARD, HEADING, NAMES, FIRST };
    static constexpr float LEFT = 1 / 2.3f;
    int tab_ = 0;   // the app begins with another only on a SHIELD or an Xperia Play

    void choose(int tab)
    {
        if (tab == tab_)
            return;
        tab_ = tab;
        list_.to_start();
        ui_redraw();
    }

    std::pair<std::string, std::string> texts(int row) const
    {
        if (row == NAMES)
            return { tr(STR_mappinginfoscreen_physical_button), tr(STR_mappinginfoscreen_ds_function) };
        const auto &[button, function] = mappings[tab_].rows[static_cast<size_t>(row - FIRST)];
        return { tr(button), tr(function) };
    }
};

// --- the BIOS files: SystemToolsScreen ---

// The app installs them from a file picker and copies its data to a folder;
// here the files are in a folder that everything can reach.
class SystemToolsScreen : public ReadingScreen {
public:
    SystemToolsScreen()
    {
        for (size_t i = 0; i < std::size(files); i++) {
            struct stat info = {};
            const std::string path = std::string(app_home()) + "/system/" + files[i].name;
            there_[i] = stat(path.c_str(), &info) == 0 && S_ISREG(info.st_mode) && info.st_size == files[i].size;
        }
    }

protected:
    std::string title() const override { return tr(STR_common_system_tools); }
    std::string subtitle() const override { return tr(STR_tools_bios_and_backup); }
    int count() const override { return FIRST + static_cast<int>(std::size(files)); }

    float row_height(int row, float width) const override
    {
        if (row == HEADING)
            return heading_height();
        if (row == TEXT)
            return draw_paragraph(0, 0, width - dp(SIDE * 2), tr(STR_tools_bios_description), 12.5f, 0) + dp(10);
        return dp(50);
    }

    void draw_row(int row, const Box &place) const override
    {
        if (row == HEADING) {
            draw_heading(place, STR_tools_nintendo_bios_optional);
            return;
        }
        if (row == TEXT) {
            draw_paragraph(place.x + dp(SIDE), place.y + dp(4), place.w - dp(SIDE * 2), tr(STR_tools_bios_description),
                           12.5f, color::TEXT2);
            return;
        }
        const size_t file = static_cast<size_t>(row - FIRST);
        const float x = place.x + dp(SIDE), text = x + dp(42 + 14), room = place.x + place.w - dp(SIDE) - text;
        draw_badge(there_[file] ? Icon::CHECK : Icon::WARNING, x, place.y + dp(4), 42,
                   there_[file] ? color::GREEN : color::RED);
        const float y = place.y + (place.h - line_height(14) - line_height(12)) / 2;
        draw_text(text, y, files[file].name, 14, color::TEXT, Face::TEXT, room);
        draw_text(text, y + line_height(14), tr(there_[file] ? STR_tools_installed_correctly
                                                             : STR_tools_missing_or_wrong_size),
                  12, color::TEXT2, Face::TEXT, room);
    }

private:
    enum { HEADING, TEXT, FIRST };
    struct File {
        const char *name;
        off_t size;
    };
    static constexpr File files[] = {
        { "nds_bios_arm7.bin", 16384 }, { "nds_bios_arm9.bin", 4096 }, { "nds_firmware.bin", 262144 },
    };
    bool there_[std::size(files)] = {};
};

// --- HelpScreen ---

struct HelpCard {
    Picture picture;
    string_id_t title, body;
};
const HelpCard help_cards[] = {
    { Symbol::DPAD, STR_help_controls, STR_help_controls_body },
    { Icon::SAVE, STR_help_save_states, STR_help_save_states_body },
    { Icon::BOLT, STR_common_cheats, STR_help_cheats_body },
    { Icon::TUNE, STR_common_settings, STR_help_settings_body },
    { Icon::HELP, STR_help_faq, STR_help_faq_body },
    { Icon::TROPHY, STR_help_what_s_new, STR_help_features_body },
    { Symbol::INFO, STR_help_about, STR_help_about_body },
};

class HelpScreen : public ReadingScreen {
protected:
    std::string title() const override { return tr(STR_common_help); }
    std::string subtitle() const override { return tr(STR_help_user_guide_and_about); }
    int count() const override { return static_cast<int>(std::size(help_cards)); }

    float row_height(int row, float width) const override
    {
        return draw_paragraph(0, 0, width - dp(SIDE * 2 + 28), tr(help_cards[row].body), 13, 0) + dp(12 + 14 + 40 + 10 + 14);
    }

    void draw_row(int row, const Box &place) const override
    {
        const HelpCard &card = help_cards[row];
        const Box box = { place.x + dp(SIDE), place.y + dp(6), place.w - dp(SIDE * 2), place.h - dp(12) };
        fill(box.x, box.y, box.w, box.h, color::SURFACE, 16);
        draw_badge(card.picture, box.x + dp(14), box.y + dp(14), 40, color::GREEN);
        draw_text_in(box.x + dp(14 + 40 + 12), box.y + dp(14), box.w - dp(14 * 2 + 40 + 12), dp(40),
                     upper_case(tr(card.title)), 11.5f, color::GREEN, Face::BOLD, 0);
        draw_paragraph(box.x + dp(14), box.y + dp(14 + 40 + 10), box.w - dp(28), tr(card.body), 13, color::TEXT2);
    }
};

// --- LicensesScreen ---

std::string without_end(const std::string &file) { return file.substr(0, file.size() - 4); }

class LicenseScreen : public ReadingScreen {
public:
    explicit LicenseScreen(const std::string &file) : title_(without_end(file))
    {
        std::ifstream in(licenses_folder + "/" + file, std::ios::binary);
        std::ostringstream all;
        all << in.rdbuf();
        std::string text;
        for (char c : all.str()) {
            if (c == '\t')
                text += "    ";
            else if (c == '\n' || static_cast<unsigned char>(c) >= ' ')
                text += c;      // without the form feeds of the GPL
        }
        for (size_t at = 0; at < text.size();) {
            const size_t end = text.find("\n\n", at);
            const std::string part = text.substr(at, end == std::string::npos ? end : end - at);
            if (part.find_first_not_of(" \n") != std::string::npos)
                parts_.push_back(part);
            at = end == std::string::npos ? text.size() : end + 2;
        }
        if (!in || parts_.empty())
            parts_ = { tr(STR_licenses_load_error) };
    }

protected:
    std::string title() const override { return title_; }
    std::string subtitle() const override { return tr(STR_licenses_title); }
    int count() const override { return static_cast<int>(parts_.size()); }

    float row_height(int row, float width) const override
    {
        return draw_paragraph(0, 0, width - dp(SIDE * 2), parts_[static_cast<size_t>(row)], 12, 0) + top(row) + dp(12);
    }

    void draw_row(int row, const Box &place) const override
    {
        draw_paragraph(place.x + dp(SIDE), place.y + top(row), place.w - dp(SIDE * 2), parts_[static_cast<size_t>(row)],
                       12, color::TEXT2);
    }

private:
    std::string title_;
    std::vector<std::string> parts_;

    static float top(int row) { return row == 0 ? dp(12) : 0; }
};

class LicensesScreen : public Screen {
public:
    LicensesScreen()
    {
        if (DIR *folder = opendir(licenses_folder.c_str())) {
            while (const dirent *entry = readdir(folder)) {
                const std::string name = entry->d_name;
                if (name.size() > 4 && name.compare(name.size() - 4, 4, ".txt") == 0)
                    files_.push_back(name);
            }
            closedir(folder);
        }
        std::sort(files_.begin(), files_.end());
        for (const std::string &file : files_)
            rows_.nav(without_end(file), "", [file] { ui_push(std::make_unique<LicenseScreen>(file)); });
    }

    void draw(float width, float height) override
    {
        const std::vector<Hint> hints = { { "", tr(STR_common_navigate) }, { tr(STR_button_a), tr(STR_common_open) },
                                          { tr(STR_button_b), tr(STR_common_back) } };
        const Box place = scaffold(width, height, tr(STR_licenses_title), "", hints, [this] { ui_pop(this); });
        if (files_.empty())
            draw_paragraph(place.x + dp(SIDE), place.y + dp(SIDE), place.w - dp(SIDE * 2), tr(STR_licenses_load_error), 13,
                           color::TEXT2);
        else
            rows_.draw(centered(place, 680));
    }

    void key(int code, bool down) override
    {
        if (down && rows_.key(code) == MenuCursor::CANCEL)
            ui_pop(this);
    }

private:
    std::vector<std::string> files_;
    RowList rows_;
};

}

ScreenPtr make_mapping_info_screen() { return std::make_unique<MappingInfoScreen>(); }
ScreenPtr make_system_tools_screen() { return std::make_unique<SystemToolsScreen>(); }
ScreenPtr make_help_screen() { return std::make_unique<HelpScreen>(); }
ScreenPtr make_licenses_screen() { return std::make_unique<LicensesScreen>(); }
