// ra_http of ../src/ra.h with libcurl in a thread of its own.
//
// Nobody waits for a server: request() and done() only take a lock, and
// cancel_all() leaves the network alone. The texts of a request have a password
// or a token in them. They are not in any message and are overwritten after it.
#include "ra.h"

#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <cstring>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include <curl/curl.h>

namespace {

// The app's OkHttp waits 10 seconds for a connection and for each answer.
constexpr long CONNECT_SECONDS = 10, SILENT_SECONDS = 10, WHOLE_SECONDS = 120;
constexpr long CONNECTIONS = 10, REDIRECTS = 3;
constexpr size_t MOST_BYTES = 16 << 20;
constexpr int STOP_MS = 300;

struct Transfer {
    unsigned long number = 0;
    std::string url, post, type, agent, body;
    bool has_post = false;
    CURL *easy = nullptr;
    curl_slist *headers = nullptr;

    ~Transfer()
    {
        curl_easy_cleanup(easy);
        curl_slist_free_all(headers);
        if (!post.empty())
            explicit_bzero(post.data(), post.size());
    }
};

struct Waiting {
    ra_done_fn done;
    void *user;
};

struct Answer {
    Waiting to;
    int status;
    std::string body;
};

struct Shared {
    std::mutex mutex;
    std::condition_variable over;
    std::vector<std::unique_ptr<Transfer>> wanted;
    std::map<unsigned long, Waiting> open; // by the number of the transfer
    std::vector<Answer> finished;
    bool quit = false, ended = false;
    CURLM *multi = curl_multi_init();
    CURLcode problem = CURLE_OK; // the last one in the log
};

struct Http {
    std::shared_ptr<Shared> shared;
    std::thread thread;
    unsigned long numbers = 0;
    std::vector<Answer> cancelled; // of a thread that is gone
};
}
// It is never destroyed: the client's thread may outlive main() when it is stuck
// at the end, and a thread that nobody has joined would end the program there.
static Http &http = *new Http;

static size_t keep(char *data, size_t, size_t size, void *user)
{
    std::string &body = static_cast<Transfer *>(user)->body;
    if (body.size() + size > MOST_BYTES)
        return 0;
    body.append(data, size);
    return size;
}

// Plain HTTP is only for a server on this device: the one of the tests.
static bool is_loopback(const std::string &url)
{
    return url.rfind("http://127.0.0.1:", 0) == 0 || url.rfind("http://localhost:", 0) == 0;
}

static bool prepare(Transfer &transfer)
{
    CURL *easy = transfer.easy = curl_easy_init();
    if (easy == nullptr)
        return false;
    const char *protocols = is_loopback(transfer.url) ? "http" : "https";
    curl_easy_setopt(easy, CURLOPT_PRIVATE, &transfer);
    curl_easy_setopt(easy, CURLOPT_URL, transfer.url.c_str());
    curl_easy_setopt(easy, CURLOPT_PROTOCOLS_STR, protocols);
    curl_easy_setopt(easy, CURLOPT_REDIR_PROTOCOLS_STR, protocols);
    curl_easy_setopt(easy, CURLOPT_USERAGENT, transfer.agent.c_str());
    curl_easy_setopt(easy, CURLOPT_ACCEPT_ENCODING, "");
    curl_easy_setopt(easy, CURLOPT_NOSIGNAL, 1L);
#if LIBCURL_VERSION_NUM >= 0x075700
    curl_easy_setopt(easy, CURLOPT_QUICK_EXIT, 1L); // does not wait for a name server
#endif
    curl_easy_setopt(easy, CURLOPT_CONNECTTIMEOUT, CONNECT_SECONDS);
    curl_easy_setopt(easy, CURLOPT_LOW_SPEED_LIMIT, 1L);
    curl_easy_setopt(easy, CURLOPT_LOW_SPEED_TIME, SILENT_SECONDS);
    curl_easy_setopt(easy, CURLOPT_TIMEOUT, WHOLE_SECONDS);
    curl_easy_setopt(easy, CURLOPT_WRITEFUNCTION, keep);
    curl_easy_setopt(easy, CURLOPT_WRITEDATA, &transfer);
    if (transfer.has_post) {
        // What is posted has the token in it, so it goes to no other place.
        transfer.headers = curl_slist_append(transfer.headers, ("Content-Type: " + transfer.type).c_str());
        transfer.headers = curl_slist_append(transfer.headers, "Expect:");
        curl_easy_setopt(easy, CURLOPT_POSTFIELDSIZE_LARGE, static_cast<curl_off_t>(transfer.post.size()));
        curl_easy_setopt(easy, CURLOPT_POSTFIELDS, transfer.post.c_str());
        curl_easy_setopt(easy, CURLOPT_HTTPHEADER, transfer.headers);
    } else {
        curl_easy_setopt(easy, CURLOPT_FOLLOWLOCATION, 1L);
        curl_easy_setopt(easy, CURLOPT_MAXREDIRS, REDIRECTS);
    }
    return true;
}

static void finish(Shared &shared, unsigned long number, int status, std::string body)
{
    std::lock_guard lock(shared.mutex);
    auto found = shared.open.find(number);
    if (found == shared.open.end())
        return;
    shared.finished.push_back({ found->second, status, std::move(body) });
    shared.open.erase(found);
}

static void work(std::shared_ptr<Shared> shared)
{
    std::map<CURL *, std::unique_ptr<Transfer>> running;
    for (;;) {
        std::vector<std::unique_ptr<Transfer>> wanted;
        {
            std::lock_guard lock(shared->mutex);
            if (shared->quit)
                break;
            wanted.swap(shared->wanted);
        }
        for (std::unique_ptr<Transfer> &transfer : wanted) {
            CURL *easy = prepare(*transfer) ? transfer->easy : nullptr;
            if (easy != nullptr && curl_multi_add_handle(shared->multi, easy) == CURLM_OK)
                running[easy] = std::move(transfer);
            else
                finish(*shared, transfer->number, 0, "");
        }

        int left = 0;
        curl_multi_perform(shared->multi, &left);
        while (CURLMsg *message = curl_multi_info_read(shared->multi, &left)) {
            if (message->msg != CURLMSG_DONE)
                continue;
            CURL *easy = message->easy_handle;
            const CURLcode code = message->data.result;
            long status = 0;
            curl_easy_getinfo(easy, CURLINFO_RESPONSE_CODE, &status);
            Transfer &transfer = *running[easy];
            if (code != CURLE_OK && code != shared->problem)
                fprintf(stderr, "seedlessds: achievements: no answer from the server: %s\n", curl_easy_strerror(code));
            shared->problem = code;
            curl_multi_remove_handle(shared->multi, easy);
            if (code == CURLE_OK)
                finish(*shared, transfer.number, static_cast<int>(status), std::move(transfer.body));
            else
                finish(*shared, transfer.number, 0, "");
            running.erase(easy);
        }
        curl_multi_poll(shared->multi, nullptr, 0, running.empty() ? 60000 : 1000, nullptr);
    }
    for (auto &[easy, transfer] : running)
        curl_multi_remove_handle(shared->multi, easy);
    running.clear();
    std::lock_guard lock(shared->mutex);
    curl_multi_cleanup(shared->multi);
    shared->multi = nullptr;
    shared->ended = true;
    shared->over.notify_all();
}

static void curl_request(const ra_request_t *request, ra_done_fn done, void *user)
{
    static std::once_flag once;
    std::call_once(once, [] { curl_global_init(CURL_GLOBAL_DEFAULT); });

    if (!http.shared) {
        http.shared = std::make_shared<Shared>();
        if (http.shared->multi == nullptr) {
            http.shared.reset();
            http.cancelled.push_back({ { done, user }, 0, "" });
            return;
        }
        curl_multi_setopt(http.shared->multi, CURLMOPT_MAX_TOTAL_CONNECTIONS, CONNECTIONS);
        http.thread = std::thread(work, http.shared);
    }
    auto transfer = std::make_unique<Transfer>();
    transfer->number = ++http.numbers;
    transfer->url = request->url;
    transfer->has_post = request->post != nullptr;
    transfer->post = request->post != nullptr ? request->post : "";
    transfer->type = request->content_type != nullptr ? request->content_type : "application/x-www-form-urlencoded";
    transfer->agent = request->user_agent != nullptr ? request->user_agent : "SeedlessDS";
    std::lock_guard lock(http.shared->mutex);
    http.shared->open[transfer->number] = { done, user };
    http.shared->wanted.push_back(std::move(transfer));
    curl_multi_wakeup(http.shared->multi);
}

// The answers that are still open are given up at once. The thread gets a moment
// to close its connections; one that hangs is left alone with what it holds.
static void curl_cancel_all(void)
{
    if (!http.shared)
        return;
    std::unique_lock lock(http.shared->mutex);
    http.cancelled.insert(http.cancelled.end(), std::make_move_iterator(http.shared->finished.begin()),
                          std::make_move_iterator(http.shared->finished.end()));
    http.shared->finished.clear();
    for (const auto &[number, waiting] : http.shared->open)
        http.cancelled.push_back({ waiting, 0, "" });
    http.shared->open.clear();
    http.shared->wanted.clear();
    http.shared->quit = true;
    curl_multi_wakeup(http.shared->multi);
    const bool ended = http.shared->over.wait_for(lock, std::chrono::milliseconds(STOP_MS),
                                                  [] { return http.shared->ended; });
    lock.unlock();
    if (ended)
        http.thread.join();
    else
        http.thread.detach();
    http.shared.reset();
}

static void curl_done(void)
{
    std::vector<Answer> finished = std::move(http.cancelled);
    http.cancelled.clear();
    if (http.shared) {
        std::lock_guard lock(http.shared->mutex);
        finished.insert(finished.end(), std::make_move_iterator(http.shared->finished.begin()),
                        std::make_move_iterator(http.shared->finished.end()));
        http.shared->finished.clear();
    }
    for (const Answer &answer : finished) {
        const ra_answer_t out = { answer.status, answer.body.empty() ? nullptr : answer.body.c_str(),
                                  answer.body.size() };
        answer.to.done(&out, answer.to.user);
    }
}

static const ra_http_t with_curl = { curl_request, curl_cancel_all, curl_done };
extern "C" {
const ra_http_t *ra_http = &with_curl;
}
