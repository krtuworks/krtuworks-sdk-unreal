#include "BackgroundLoop.h"

#include <chrono>

namespace krtu::detail
{
BackgroundLoop::BackgroundLoop(std::function<void()> beat) : beat_(std::move(beat))
{
}

void BackgroundLoop::start()
{
    thread_ = std::thread([this] { run(); });
}

void BackgroundLoop::run()
{
    std::unique_lock<std::mutex> lock(mutex_);
    while (!stopping_.load())
    {
        wake_.wait_for(lock, std::chrono::seconds(1), [this] { return stopping_.load(); });
        if (stopping_.load()) return;
        lock.unlock();
        beat_();
        lock.lock();
    }
}

bool BackgroundLoop::stop()
{
    if (stopped_.exchange(true)) return false;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        stopping_.store(true);
    }
    wake_.notify_all();
    return true;
}

void BackgroundLoop::join()
{
    if (thread_.joinable() && thread_.get_id() != std::this_thread::get_id()) thread_.join();
}
}  // namespace krtu::detail
