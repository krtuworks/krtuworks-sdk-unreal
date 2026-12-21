#pragma once

#include <chrono>
#include <condition_variable>
#include <deque>
#include <exception>
#include <functional>
#include <mutex>
#include <optional>
#include <string>
#include <thread>

#include "KrtuworksCore/Ui.h"

namespace krtu::detail
{
/// What the two threads of a sign-in tell the one that decides: the address that was opened, the player who
/// signed in, a failure, or the player's answer to the screen.
struct UiSignInEvent
{
    enum class Kind
    {
        Opened,
        Signed,
        Failed,
        Answered
    };
    Kind kind = Kind::Answered;
    int generation = 0;
    std::string url;
    std::optional<Player> player;
    std::exception_ptr error;
    UiAnswer answer;
};

class UiMailbox
{
public:
    void post(UiSignInEvent event)
    {
        {
            std::lock_guard<std::mutex> lock(mutex_);
            queue_.push_back(std::move(event));
        }
        wake_.notify_one();
    }

    /// The next event; nothing when none came within `timeout`.
    std::optional<UiSignInEvent> next(std::chrono::milliseconds timeout)
    {
        std::unique_lock<std::mutex> lock(mutex_);
        wake_.wait_for(lock, timeout, [this] { return !queue_.empty(); });
        if (queue_.empty()) return std::nullopt;
        UiSignInEvent event = std::move(queue_.front());
        queue_.pop_front();
        return event;
    }

private:
    std::mutex mutex_;
    std::condition_variable wake_;
    std::deque<UiSignInEvent> queue_;
};

/// The thread that waits for the player's answer to the screen of a sign-in. Stopping it dismisses the screen and closes it.
class UiShower
{
public:
    explicit UiShower(UiHost& host) : host_(host) {}
    UiShower(const UiShower&) = delete;
    UiShower& operator=(const UiShower&) = delete;
    ~UiShower() { stop(); }

    /// Runs `work` on a thread of its own once the previous one has returned.
    void start(const std::function<void(const CancelToken&)>& work)
    {
        join();
        dismiss_ = CancelToken();
        const CancelToken dismiss = dismiss_;
        thread_ = std::thread([work, dismiss] { work(dismiss); });
    }

    void stop()
    {
        dismiss_.cancel();
        join();
        host_.close();
    }

private:
    void join()
    {
        if (thread_.joinable()) thread_.join();
    }

    UiHost& host_;
    CancelToken dismiss_;
    std::thread thread_;
};

/// A thread whose wait a token ends; leaving the scope ends it and waits for it.
class UiWaiter
{
public:
    UiWaiter() = default;
    UiWaiter(const UiWaiter&) = delete;
    UiWaiter& operator=(const UiWaiter&) = delete;
    ~UiWaiter() { stop(); }

    void start(const CancelToken& token, const std::function<void()>& work)
    {
        stop();
        token_ = token;
        thread_ = std::thread(work);
    }

    void stop()
    {
        token_.cancel();
        if (thread_.joinable()) thread_.join();
    }

private:
    CancelToken token_;
    std::thread thread_;
};
}  // namespace krtu::detail
