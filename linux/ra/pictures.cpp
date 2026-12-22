#include "pictures.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <deque>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <vector>

#include "app_api.h"
#include "session.h"

namespace ra {

namespace fs = std::filesystem;

static constexpr size_t MOST_BYTES = 1 << 20;       // of a file
static constexpr int SIDE = 192;                    // pixels; the largest is shown with 76 dp
static constexpr size_t MOST_WAITING = 64;          // pictures that nobody has fetched
static constexpr size_t TEXTURES = 48;
static constexpr int AT_ONCE = 6;                   // requests
static constexpr size_t MOST_FILES = 1500, LEFT_FILES = 1000;
static constexpr auto AVATAR_AGE = std::chrono::hours(24);  // the others never change
static constexpr auto AGAIN = std::chrono::seconds(60);     // after a failure

namespace {
struct Wanted {
    enum { LOADING, READY, FAILED } state = LOADING;
    Image image;
    std::chrono::steady_clock::time_point since = std::chrono::steady_clock::now();
};
}
static std::mutex lock;
// This and `queue` are never destroyed: a thread that is stuck at the end may use them.
static std::map<std::string, Wanted> &wanted = *new std::map<std::string, Wanted>; // by URL
static std::atomic<unsigned> version_number{ 1 };

unsigned pictures_version() { return version_number; }

std::string picture_name(const std::string &url)
{
    // Pictures come over HTTPS; plain HTTP is only for a server on this device.
    if (url.rfind("https://", 0) != 0 && valid_host(url.substr(0, url.find('/', 7))).empty())
        return "";
    std::string path = url.substr(0, url.find_first_of("?#"));
    path = path.substr(std::min(path.find('/', 8), path.size()));
    size_t slash = path.rfind('/');
    if (slash == std::string::npos || slash + 1 == path.size() || path.size() > 200)
        return "";
    if (slash > 0)
        slash = path.rfind('/', slash - 1);
    std::string name = path.substr(slash + 1);
    for (char &c : name)
        if (!((c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || c == '.' || c == '-'))
            c = '_';
    return name[0] == '.' ? "" : name;
}

// Returns whether it is a picture.
static bool deliver(const std::string &url, const std::string &data)
{
    Image image;
    bool good = !data.empty() && decode_png(data, image);
    if (good)
        shrink(image, SIDE);
    std::lock_guard guard(lock);
    auto found = wanted.find(url);
    if (found == wanted.end())
        return good; // nobody wants it any more
    found->second.state = good ? Wanted::READY : Wanted::FAILED;
    found->second.image = std::move(image);
    found->second.since = std::chrono::steady_clock::now();
    version_number++;
    return good;
}

static std::string read_file(const fs::path &path)
{
    std::ifstream file(path, std::ios::binary);
    std::string data(MOST_BYTES + 1, '\0');
    file.read(data.data(), static_cast<std::streamsize>(data.size()));
    data.resize(static_cast<size_t>(std::max<std::streamsize>(file.gcount(), 0)));
    return data.size() > MOST_BYTES ? "" : data;
}

void tidy_pictures(const std::string &folder)
{
    std::error_code problem, ignored;
    std::vector<std::pair<fs::file_time_type, fs::path>> files;
    // A card with errors gives a part of the names; `++` would throw then.
    for (fs::directory_iterator entry(folder, problem), end; !problem && entry != end; entry.increment(problem))
        files.emplace_back(entry->last_write_time(ignored), entry->path());
    if (files.size() <= MOST_FILES)
        return;
    std::sort(files.begin(), files.end());
    files.resize(files.size() - LEFT_FILES);
    for (const auto &[time, path] : files)
        fs::remove(path, ignored);
}

// A picture that is lost with the power is loaded again, so nothing waits for
// the card here. An unfinished one is not a PNG and loaded again too.
static void keep_file(const fs::path &path, const std::string &data)
{
    static bool tidied; // once is enough for each start
    std::error_code problem;
    fs::create_directories(path.parent_path(), problem);
    if (!tidied)
        tidy_pictures(path.parent_path());
    tidied = true;
    const fs::path temporary = path.string() + ".new";
    std::ofstream(temporary, std::ios::binary) << data;
    fs::rename(temporary, path, problem);
}

// --- the client's thread: a few requests at a time ---

static std::deque<std::pair<std::string, fs::path>> &queue = *new std::deque<std::pair<std::string, fs::path>>;
static int running;

static void next_request()
{
    while (running < AT_ONCE && !queue.empty()) {
        auto [url, path] = std::move(queue.front());
        queue.pop_front();
        running++;
        get(url, [url = url, path = path](int status, std::string body) {
            running--;
            if (status != 200 || body.size() > MOST_BYTES)
                body.clear();
            post_file_job([url, path, body = std::move(body)] {
                if (deliver(url, body))
                    keep_file(path, body);
            });
            next_request();
        });
    }
}

void stop_pictures() { queue.clear(); }

static void load(const std::string &url, const std::string &name, const std::string &home)
{
    const fs::path path = fs::path(home) / "cache" / "ra" / name;
    post_file_job([url, name, path] {
        std::error_code problem;
        const auto written = fs::last_write_time(path, problem);
        const bool old = problem || (name.rfind("UserPic_", 0) == 0
                                     && fs::file_time_type::clock::now() - written > AVATAR_AGE);
        const std::string data = old ? "" : read_file(path);
        Image image;
        if (!data.empty() && decode_png(data, image)) {
            deliver(url, data);
            return;
        }
        if (!post([url, path] {
                queue.emplace_back(url, path);
                next_request();
            }))
            deliver(url, "");
    });
}

// --- the main thread ---

void Pictures::begin()
{
    frame_++;
    if (slots_.size() <= TEXTURES)
        return;
    for (auto slot = slots_.begin(); slot != slots_.end();) {
        if (slot->second.used + 1 < frame_) {
            texture_free(slot->second.texture);
            slot = slots_.erase(slot);
        } else {
            ++slot;
        }
    }
}

ImTextureID Pictures::get(const std::string &url)
{
    if (url.empty())
        return 0;
    auto slot = slots_.find(url);
    if (slot != slots_.end()) {
        slot->second.used = frame_;
        return slot->second.texture;
    }
    Image image;
    {
        std::lock_guard guard(lock);
        auto found = wanted.find(url);
        const auto now = std::chrono::steady_clock::now();
        if (found != wanted.end() && found->second.state == Wanted::FAILED && now - found->second.since > AGAIN) {
            wanted.erase(found);
            found = wanted.end();
        }
        if (found == wanted.end()) {
            const std::string name = picture_name(url);
            if (wanted.size() >= MOST_WAITING)
                std::erase_if(wanted, [](const auto &item) { return item.second.state != Wanted::LOADING; });
            Wanted &item = wanted[url];
            if (name.empty())
                item.state = Wanted::FAILED;
            else
                load(url, name, app_home());
            return 0;
        }
        if (found->second.state != Wanted::READY)
            return 0;
        image = std::move(found->second.image);
        wanted.erase(found);
    }
    const ImTextureID texture = texture_rgba(image.width, image.height, image.pixels.data(), true);
    slots_[url] = { texture, frame_ };
    return texture;
}

void Pictures::clear()
{
    for (const auto &[url, slot] : slots_)
        texture_free(slot.texture);
    slots_.clear();
}

void forget_pictures()
{
    post(stop_pictures);
    std::lock_guard guard(lock);
    wanted.clear();
}

}
