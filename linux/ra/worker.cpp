#include "worker.h"

#include <condition_variable>
#include <deque>
#include <mutex>
#include <thread>

namespace ra {

struct Worker::Shared {
    std::mutex mutex;
    std::condition_variable wake, over;
    std::deque<std::function<void()>> jobs;
    bool quit = false, ended = false;
    std::thread thread;
};

void Worker::post(std::function<void()> job)
{
    if (!shared_) {
        shared_ = std::make_shared<Shared>();
        shared_->thread = std::thread([shared = shared_] {
            std::unique_lock lock(shared->mutex);
            for (;;) {
                shared->wake.wait(lock, [&] { return shared->quit || !shared->jobs.empty(); });
                if (shared->jobs.empty())
                    break;
                std::function<void()> next = std::move(shared->jobs.front());
                shared->jobs.pop_front();
                lock.unlock();
                next();
                next = nullptr;
                lock.lock();
            }
            shared->ended = true;
            shared->over.notify_all();
        });
    }
    std::lock_guard lock(shared_->mutex);
    shared_->jobs.push_back(std::move(job));
    shared_->wake.notify_one();
}

void Worker::stop(int ms)
{
    if (!shared_)
        return;
    std::unique_lock lock(shared_->mutex);
    shared_->quit = true;
    shared_->wake.notify_one();
    const bool ended = shared_->over.wait_for(lock, std::chrono::milliseconds(ms), [&] { return shared_->ended; });
    lock.unlock();
    if (ended)
        shared_->thread.join();
    else
        shared_->thread.detach();
    shared_.reset();
}

}
