// One thread that does things in their order, such as writing files.
#pragma once

#include <functional>
#include <memory>

namespace ra {

class Worker {
public:
    // The thread starts with the first job.
    void post(std::function<void()> job);
    // Does what is left, but waits no longer than this. A job that hangs, on a
    // card for example, is left alone with what it holds.
    void stop(int ms);

private:
    struct Shared;
    std::shared_ptr<Shared> shared_;
};

}
