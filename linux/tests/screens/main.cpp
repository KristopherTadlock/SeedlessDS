#include <filesystem>
#include <fstream>
#include <sstream>

#include "screens.h"
#include "tests.h"

std::string place, prefs_place, licenses;

std::string file_text(const std::string &path)
{
    std::ifstream in(path, std::ios::binary);
    std::ostringstream all;
    all << in.rdbuf();
    return all.str();
}

void make_file(const std::string &path, const std::string &text)
{
    std::filesystem::create_directories(std::filesystem::path(path).parent_path());
    std::ofstream(path, std::ios::binary) << text;
}

void show(ScreenPtr screen)
{
    ui_close_all();
    ui_push(std::move(screen));
    frame();
    frame();
}

static std::string key_of_screen()
{
    std::string all;
    for (const Drawn &d : drawn)
        all += d.text + "\n" + std::to_string(static_cast<int>(d.y)) + "\n";
    return all;
}

static std::string without_spaces(std::string text)
{
    std::erase_if(text, [](char c) { return c == ' ' || c == '\n'; });
    return text;
}

bool has(const std::string &text)
{
    std::string all;
    for (const Drawn &d : drawn)
        all += d.text;
    return without_spaces(all).find(without_spaces(text)) != std::string::npos;
}

void tap_row(const std::string &text)
{
    find_row(text);
    tap_text(text);
}

void find_row(const std::string &text)
{
    if (!on_screen(text))
        press_times(KEY_UP, 40);
    for (int i = 0; i < 200 && !on_screen(text); i++)
        press(KEY_DOWN);
    if (!on_screen(text)) {
        check_failures++;
        std::cerr << "FAILED: \"" << text << "\" is not in: " << screen_texts() << "\n";
    }
}

std::set<std::string> all_texts()
{
    std::set<std::string> all;
    int same = 0;
    // A row without a change of the texts can be a row that only the cursor
    // has moved to; a whole display of them is the end.
    for (int i = 0; i < 400 && same < 12; i++) {
        for (const Drawn &d : drawn)
            all.insert(d.text);
        const std::string before = key_of_screen();
        press(KEY_DOWN);
        same = key_of_screen() == before ? same + 1 : 0;
    }
    return all;
}

void enter_text(const std::string &text)
{
    SDL_Event event = {};
    event.type = SDL_TEXTINPUT;
    for (size_t i = 0; i < text.size(); i += 24) { // an event has room for 32
        snprintf(event.text.text, sizeof event.text.text, "%s", text.substr(i, 24).c_str());
        ui_event(&event);
    }
    press(KEY_ENTER);
    frame();
}

int main(int count, char **arguments)
{
    if (count != 3) {
        std::cerr << "a folder and the licences' folder are missing\n";
        return 2;
    }
    place = arguments[1];
    licenses = arguments[2];
    std::filesystem::remove_all(place);
    std::filesystem::create_directories(place);
    if (SDL_Init(SDL_INIT_VIDEO) != 0) {
        std::cerr << SDL_GetError() << "\n";
        return 1;
    }
    for (auto test : { test_settings, test_screens, test_cheats }) {
        test();
        ui_stop();
        core = FakeCore();
    }
    test_stop();
    SDL_Quit();
    return check_result("screens");
}
