#pragma once

#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <mutex>

#include "KrtuworksCore/Error.h"
#include "KrtuworksCore/Export.h"

namespace krtu
{
/// A wait for something that happens once, like a game service's first answer at launch. `answer()` ends the wait for good (also for
/// every later `wait`); `wait` says whether it was answered, giving up when `limit` has passed or `cancel` is set. It waits in short
/// slices, so a cancel is noticed at once, and must never be called on the thread that has to deliver the answer.
class KRTU_API AnswerWait
{
public:
    void answer()
    {
        {
            std::lock_guard<std::mutex> lock(mutex_);
            answered_ = true;
        }
        changed_.notify_all();
    }

    bool wait(std::chrono::milliseconds limit, const CancelToken& cancel)
    {
        const auto until = std::chrono::steady_clock::now() + limit;
        std::unique_lock<std::mutex> lock(mutex_);
        while (!answered_ && !cancel.cancelled())
        {
            const auto now = std::chrono::steady_clock::now();
            if (now >= until) break;
            changed_.wait_for(lock, (std::min)(std::chrono::duration_cast<std::chrono::milliseconds>(until - now), std::chrono::milliseconds(50)));
        }
        return answered_;
    }

private:
    std::mutex mutex_;
    std::condition_variable changed_;
    bool answered_ = false;
};
}  // namespace krtu
