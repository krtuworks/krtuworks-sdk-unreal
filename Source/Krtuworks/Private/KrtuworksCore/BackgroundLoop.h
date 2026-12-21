#pragma once

#include <atomic>
#include <condition_variable>
#include <functional>
#include <mutex>
#include <thread>

namespace krtu::detail
{
/// The client's beat: a thread that runs `beat` once a second until it is told to stop, and the flag every part reads
/// to know the client is winding down. `mutex_` guards only the wait of the thread (with `wake_`) and the write of
/// `stopping_` that ends it; `beat` runs outside it.
class BackgroundLoop
{
public:
    explicit BackgroundLoop(std::function<void()> beat);

    /// Starts the thread (a client without a background loop is beaten by its host through `tick`).
    void start();
    /// Tells the thread to end and wakes it; the first call of the winding down says so (true).
    bool stop();
    /// Waits for the thread (not from the thread itself, which would wait for itself).
    void join();
    /// The client is winding down: nothing starts again.
    bool stopping() const { return stopping_.load(); }

private:
    void run();

    std::function<void()> beat_;
    std::mutex mutex_;
    std::condition_variable wake_;
    std::atomic<bool> stopping_{false};
    std::atomic<bool> stopped_{false};
    std::thread thread_;
};
}  // namespace krtu::detail
