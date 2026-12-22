// The parts of ra/ that need neither a server nor a game.
#include <atomic>
#include <cerrno>
#include <chrono>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <thread>

#include <dirent.h>
#include <dlfcn.h>
#include <sys/stat.h>

#include "account.h"
#include "check.h"
#include "make_png.h"
#include "pictures.h"
#include "png.h"
#include "ra.h"
#include "seedlessds/nds.h"
#include "sound.h"
#include "worker.h"

namespace fs = std::filesystem;
using namespace ra;

extern "C" {
void *nds_main_ram(nds_t *) { return nullptr; }
unsigned audio_rate(void) { return 0; }
void audio_add(const int16_t *, size_t) { }
}

// A card with a bad place: the folder ends with an error after some names. The
// C++ library asks these two in place of the system's.
static int names_left = -1, bad_reads;

template <typename Entry>
static Entry *next_name(const char *function, DIR *folder)
{
    if (names_left == 0) {
        bad_reads++;
        errno = EIO;
        return nullptr;
    }
    if (names_left > 0)
        names_left--;
    return reinterpret_cast<Entry *(*)(DIR *)>(dlsym(RTLD_NEXT, function))(folder);
}

#define EXPORT __attribute__((visibility("default")))
extern "C" {
EXPORT struct dirent *readdir(DIR *folder) { return next_name<struct dirent>("readdir", folder); }
EXPORT struct dirent64 *readdir64(DIR *folder) { return next_name<struct dirent64>("readdir64", folder); }
}

static std::string home;

static std::string read(const std::string &path)
{
    std::ifstream file(path, std::ios::binary);
    return { std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>() };
}

static void write(const std::string &path, const std::string &text) { std::ofstream(path, std::ios::binary) << text; }

// --- files ---

static void test_settings()
{
    const std::string path = home + "/ra_settings.xml";
    Settings s = load_settings(home); // there is no file
    CHECK(!s.enabled && s.notifications && s.sound && s.rich_presence);
    CHECK(!s.encore && !s.unofficial && !s.spectator && !s.show_rich_presence);

    // as Android writes it, with a value that is not ours
    write(path, "<?xml version='1.0' encoding='utf-8' standalone='yes' ?>\n<map>\n"
                "    <boolean name=\"sound\" value=\"false\" />\n    <boolean name=\"enabled\" value=\"true\" />\n"
                "    <string name=\"other\">stays</string>\n</map>\n");
    s = load_settings(home);
    CHECK(s.enabled && !s.sound && s.notifications);
    s.spectator = true;
    CHECK(save_settings(home, s));
    const std::string text = read(path);
    CHECK(text.find("<boolean name=\"spectator\" value=\"true\" />") != std::string::npos);
    CHECK(text.find("<string name=\"other\">stays</string>") != std::string::npos);
    CHECK(!fs::exists(path + ".new"));
    s = load_settings(home);
    CHECK(s.enabled && !s.sound && s.spectator && !s.encore);
}

static void test_login_file()
{
    const std::string path = home + "/ra_token";
    CHECK(!load_login(home));
    umask(0);
    CHECK(save_login(home, { "Kim", "abc123" }));
    struct stat info = {};
    CHECK_EQUAL(stat(path.c_str(), &info), 0);
    CHECK_EQUAL(info.st_mode & 0777, 0600);
    CHECK_EQUAL(read(path), "Kim\nabc123\n");
    chmod(path.c_str(), 0644); // copied by hand
    const Login login = load_login(home);
    CHECK_EQUAL(login.user, "Kim");
    CHECK_EQUAL(login.token, "abc123");
    stat(path.c_str(), &info);
    CHECK_EQUAL(info.st_mode & 0777, 0600);
    for (const char *bad : { "", "Kim", "Kim\nabc", "\n\n", "Kim\n\n", "\nabc\n" }) {
        write(path, bad);
        CHECK(!load_login(home));
    }
    delete_login(home);
    CHECK(!fs::exists(path));
}

static void test_host()
{
    CHECK_EQUAL(valid_host("http://127.0.0.1:8080"), "http://127.0.0.1:8080");
    CHECK_EQUAL(valid_host(" http://LocalHost:80/dorequest.php\n"), "http://localhost:80");
    for (const char *bad : { "", "http://127.0.0.1", "https://127.0.0.1:80", "http://127.0.0.2:80", "http://example.com:80",
                             "http://127.0.0.1:0", "http://127.0.0.1:65536", "http://127.0.0.1:80@example.com/",
                             "http://localhost.example.com:80", "http://127.0.0.1:80/other", "ftp://localhost:21" })
        CHECK_EQUAL(valid_host(bad), "");
    CHECK_EQUAL(load_host(home), "");
    write(home + "/ra_host_override.xml", "<?xml version='1.0' encoding='utf-8' standalone='yes' ?>\n<map>\n"
                                          "    <string name=\"client_host\">http://127.0.0.1:99</string>\n</map>\n");
    CHECK_EQUAL(load_host(home), "http://127.0.0.1:99");
}

static void test_picture_names()
{
    CHECK_EQUAL(picture_name("https://media.retroachievements.org/Badge/12345_lock.png"), "Badge_12345_lock.png");
    CHECK_EQUAL(picture_name("https://media.retroachievements.org/UserPic/Kim.png?a=/b"), "UserPic_Kim.png");
    CHECK_EQUAL(picture_name("http://127.0.0.1:99/Images/1.png"), "Images_1.png");
    CHECK_EQUAL(picture_name("https://x.org/a/../etc"), ""); // no name that starts with a dot
    for (const char *bad : { "", "http://example.com/Badge/1.png", "file:///etc/passwd", "https://x.org", "https://x.org/",
                             "https://x.org/a/" })
        CHECK_EQUAL(picture_name(bad), "");
}

// --- pictures ---

static std::string pixel(const Image &image, int x, int y)
{
    char text[16];
    const uint8_t *p = &image.pixels[static_cast<size_t>(y * image.width + x) * 4];
    snprintf(text, sizeof text, "%02x%02x%02x%02x", p[0], p[1], p[2], p[3]);
    return text;
}

static void test_png()
{
    using namespace std::string_literals;
    Image image;
    // true colour: each of the five filters
    const std::string rows = "\0\x10\x20\x30\x40\x50\x60"s + "\1\x01\x02\x03\x01\x01\x01"s + "\2\x01\x01\x01\x01\x01\x01"s
        + "\3\x01\x01\x01\x01\x01\x01"s + "\4\x01\x01\x01\x01\x01\x01"s;
    CHECK(decode_png(png(2, 5, 8, 2, rows), image));
    CHECK_EQUAL(image.width, 2);
    CHECK_EQUAL(image.height, 5);
    CHECK_EQUAL(pixel(image, 1, 0), "405060ff");
    CHECK_EQUAL(pixel(image, 0, 1), "010203ff");
    CHECK_EQUAL(pixel(image, 1, 1), "020304ff");
    CHECK_EQUAL(pixel(image, 1, 2), "030405ff");
    CHECK_EQUAL(pixel(image, 0, 3), "020203ff");
    CHECK_EQUAL(pixel(image, 1, 3), "030405ff");
    CHECK_EQUAL(pixel(image, 0, 4), "030304ff");
    CHECK_EQUAL(pixel(image, 1, 4), "040506ff");

    CHECK(decode_png(png(1, 1, 8, 6, "\0\x01\x02\x03\x80"s), image));
    CHECK_EQUAL(pixel(image, 0, 0), "01020380");
    CHECK(decode_png(png(3, 1, 8, 0, "\0\x00\x7f\xff"s), image));
    CHECK_EQUAL(pixel(image, 1, 0), "7f7f7fff");
    CHECK(decode_png(png(1, 1, 8, 4, "\0\x40\x20"s), image));
    CHECK_EQUAL(pixel(image, 0, 0), "40404020");
    CHECK(decode_png(png(1, 1, 16, 2, "\0\x11\xff\x22\xff\x33\xff"s), image));
    CHECK_EQUAL(pixel(image, 0, 0), "112233ff");
    // a palette of four colours, one of them clear
    const std::string palette = chunk("PLTE", "\x01\x01\x01\x02\x02\x02\x03\x03\x03\x04\x04\x04") + chunk("tRNS", "\xff\x00"s);
    CHECK(decode_png(png(5, 1, 2, 3, "\0\x1b\x40"s, palette), image));
    CHECK_EQUAL(pixel(image, 0, 0), "010101ff");
    CHECK_EQUAL(pixel(image, 1, 0), "02020200");
    CHECK_EQUAL(pixel(image, 3, 0), "040404ff");
    CHECK_EQUAL(pixel(image, 4, 0), "02020200");

    // what is not a picture
    const std::string good = png(2, 5, 8, 2, rows);
    CHECK(!decode_png("", image));
    CHECK(!decode_png("<html>not found</html>", image));
    for (size_t size = 0; size < good.size() - 12; size++) // without its end chunk it may be taken
        CHECK(!decode_png(good.substr(0, size), image));
    CHECK(!decode_png(png(2, 5, 8, 2, rows.substr(1)), image));     // a byte is missing
    CHECK(!decode_png(png(2, 5, 8, 2, rows, "", 1), image));        // interlaced
    CHECK(!decode_png(png(20000, 20000, 8, 2, rows), image));
    CHECK(!decode_png(png(0, 5, 8, 2, rows), image));
    CHECK(!decode_png(png(5, 1, 2, 3, "\0\x1b\x40"s), image));      // no palette
    // damaged at each place: refused, or still of its size
    for (size_t at = 0; at < good.size(); at++) {
        std::string bad = good;
        bad[at] = static_cast<char>(bad[at] ^ 0xff);
        if (decode_png(bad, image))
            CHECK_EQUAL(image.pixels.size(), static_cast<size_t>(image.width * image.height) * 4);
    }

    CHECK(decode_png(png(4, 2, 8, 0, "\0\x10\x20\x30\x40\0\x10\x20\x30\x40"s), image));
    shrink(image, 2);
    CHECK_EQUAL(image.width, 2);
    CHECK_EQUAL(image.height, 1);
    CHECK_EQUAL(pixel(image, 0, 0), "181818ff");
    shrink(image, 2);
    CHECK_EQUAL(image.width, 2);
}

static void test_tidy()
{
    const std::string folder = home + "/pictures";
    fs::create_directories(folder);
    const auto first = fs::file_time_type::clock::now() - std::chrono::hours(48);
    for (int i = 0; i < 1502; i++) {
        const std::string path = folder + "/" + std::to_string(i) + ".png";
        write(path, "x");
        fs::last_write_time(path, first + std::chrono::seconds(i));
    }
    auto count = [&] { return std::distance(fs::directory_iterator(folder), fs::directory_iterator()); };
    for (int names : { 0, 1, 700 }) {
        names_left = names;
        bad_reads = 0;
        tidy_pictures(folder); // an exception here would end the program
        names_left = -1;
        CHECK(bad_reads > 0);
        CHECK_EQUAL(count(), 1502);
    }
    tidy_pictures(home + "/none");
    tidy_pictures(folder);
    CHECK_EQUAL(count(), 1000);
    CHECK(!fs::exists(folder + "/501.png") && fs::exists(folder + "/502.png"));
    tidy_pictures(folder);
    CHECK_EQUAL(count(), 1000);
}

// --- the sound and the thread ---

static void test_sound()
{
    const std::vector<int16_t> samples = unlock_samples(44100);
    CHECK_EQUAL(samples.size(), 5733u + 11466u); // 0.13 and 0.26 seconds
    int peak = 0;
    for (int16_t sample : samples)
        peak = std::max(peak, std::abs(static_cast<int>(sample)));
    CHECK(peak > 13000 && peak < 16384);
    CHECK_EQUAL(samples[0], 0);
}

static void test_worker()
{
    using Clock = std::chrono::steady_clock;
    std::string order;
    Worker worker;
    worker.stop(10); // nothing was started
    for (char c = 'a'; c <= 'j'; c++)
        worker.post([&order, c] { order += c; });
    worker.stop(5000);
    CHECK_EQUAL(order, "abcdefghij"); // what was left is done
    worker.post([&order] { order = "again"; });
    worker.stop(5000);
    CHECK_EQUAL(order, "again");

    // one that hangs is not waited for
    auto done = std::make_shared<std::atomic<bool>>(false);
    worker.post([done] {
        std::this_thread::sleep_for(std::chrono::milliseconds(700));
        *done = true;
    });
    const auto began = Clock::now();
    worker.stop(100);
    CHECK(Clock::now() - began < std::chrono::milliseconds(500));
    while (!*done)
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
}

int main(int, char **arguments)
{
    home = arguments[1];
    fs::remove_all(home);
    fs::create_directories(home);
    test_settings();
    test_login_file();
    test_host();
    test_picture_names();
    test_png();
    test_tidy();
    test_sound();
    test_worker();
    return check_result("ra-units");
}
