// http_curl.cpp against the server of http_test.py.
#include <chrono>
#include <map>
#include <string>
#include <thread>

#include "check.h"
#include "ra.h"

using Clock = std::chrono::steady_clock;

struct Result {
    int calls = 0, status = -1;
    size_t size = 0;
    std::string body;
    std::thread::id thread;
};
static std::map<std::string, Result> results;

static void on_answer(const ra_answer_t *answer, void *user)
{
    Result &result = *static_cast<Result *>(user);
    result.calls++;
    result.status = answer->status;
    result.size = answer->size;
    result.body.assign(answer->body != nullptr ? answer->body : "", answer->body != nullptr ? answer->size : 0);
    result.thread = std::this_thread::get_id();
}

static void request(const std::string &name, const std::string &url, const char *post = nullptr)
{
    // the texts are only there during the call
    std::string address = url, agent = "Test/1 clause";
    const ra_request_t out = { address.c_str(), post, nullptr, agent.c_str() };
    ra_http->request(&out, on_answer, &results[name]);
    address.assign(address.size(), '?');
    agent.assign(agent.size(), '?');
}

static double wait_for(const std::string &name, double seconds)
{
    const auto began = Clock::now();
    std::chrono::duration<double> took{};
    while (results[name].calls == 0 && took.count() < seconds) {
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
        ra_http->done();
        took = Clock::now() - began;
    }
    return took.count();
}

int main(int, char **arguments)
{
    const std::string server = arguments[1], closed = arguments[2];
    if (arguments[3] != nullptr) {
        // main() ends while nobody could wait for the client: ra_stop() of a stuck one
        request("open", server + "/hang");
        std::this_thread::sleep_for(std::chrono::milliseconds(200));
        std::cout << "left with a request that is open\n";
        return 0;
    }
    ra_http->done(); // nothing was asked for
    ra_http->cancel_all();

    request("get", server + "/hello?x=1");
    CHECK_EQUAL(results["get"].calls, 0); // not before done()
    wait_for("get", 10);
    CHECK_EQUAL(results["get"].status, 200);
    CHECK_EQUAL(results["get"].body, "hello x=1");
    CHECK(results["get"].thread == std::this_thread::get_id());
    request("post", server + "/post", "t=SECRET&a=1");
    wait_for("post", 10);
    CHECK_EQUAL(results["post"].body, "hello t=SECRET&a=1");
    request("missing", server + "/missing");
    wait_for("missing", 10);
    CHECK_EQUAL(results["missing"].status, 404);
    CHECK_EQUAL(results["missing"].body, "not here");
    request("empty", server + "/empty");
    wait_for("empty", 10);
    CHECK_EQUAL(results["empty"].status, 200);
    CHECK_EQUAL(results["empty"].size, 0u);

    // a redirect is followed for a picture, but only to the same kind of server
    request("redirect", server + "/redirect");
    wait_for("redirect", 10);
    CHECK_EQUAL(results["redirect"].body, "hello ");
    for (const char *path : { "/away", "/file", "/drop", "/large" }) {
        request(path, server + path);
        CHECK(wait_for(path, 20) < 15);
        CHECK_EQUAL(results[path].status, 0);
        CHECK_EQUAL(results[path].size, 0u);
    }
    // and never for what is posted
    request("posted", server + "/redirect", "t=SECRET");
    wait_for("posted", 10);
    CHECK_EQUAL(results["posted"].status, 302);

    request("closed", closed + "/hello");
    CHECK(wait_for("closed", 10) < 5);
    CHECK_EQUAL(results["closed"].status, 0);
    // plain HTTP to another place, and other protocols
    for (const char *url : { "http://example.invalid/", "http://127.0.0.1.example.invalid:80/", "file:///etc/hostname" }) {
        request(url, url);
        CHECK(wait_for(url, 10) < 5);
        CHECK_EQUAL(results[url].status, 0);
    }

    // a server that takes the request and says nothing
    request("silent", server + "/hang");
    request("beside", server + "/hello");
    wait_for("beside", 5); // the others do not wait for it
    CHECK_EQUAL(results["beside"].status, 200);
    CHECK_EQUAL(results["silent"].calls, 0);
    const double silent = wait_for("silent", 30);
    CHECK_EQUAL(results["silent"].status, 0);
    CHECK(silent > 7 && silent < 15);

    // the end while requests are under way
    for (int i = 0; i < 20; i++)
        request("cancel " + std::to_string(i), server + "/hang");
    std::this_thread::sleep_for(std::chrono::milliseconds(200));
    const auto began = Clock::now();
    ra_http->cancel_all();
    const std::chrono::duration<double> took = Clock::now() - began;
    CHECK(took.count() < 0.4);
    CHECK_EQUAL(results["cancel 0"].calls, 0);
    ra_http->done();
    ra_http->done();
    for (int i = 0; i < 20; i++) {
        CHECK_EQUAL(results["cancel " + std::to_string(i)].calls, 1);
        CHECK_EQUAL(results["cancel " + std::to_string(i)].status, 0);
    }

    // and a new start after it
    request("again", server + "/hello?y=2");
    wait_for("again", 10);
    CHECK_EQUAL(results["again"].body, "hello y=2");
    ra_http->cancel_all();
    for (const auto &[name, result] : results)
        CHECK_EQUAL(name + " " + std::to_string(result.calls), name + " 1");
    return check_result("ra-http, C++");
}
