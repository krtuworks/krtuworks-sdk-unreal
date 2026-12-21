#pragma once

#include <cstdint>
#include <functional>
#include <optional>
#include <string>

#include "PlatformAccount.h"
#include "Progress.h"

namespace krtu::detail
{
/// The player's progress as the app calls it: stats, scores and achievements go into the durable queue and are sent
/// soon; the progress read learns the stat kinds and the platform's ids. No state and no lock of its own.
class ProgressApi
{
public:
    /// `platform` is the platform's services of a game (null otherwise): an achievement is also unlocked there while the session mirrors.
    ProgressApi(const Resolved& opts, Api& api, ProgressQueue& progress, PlatformAccount& account, PlatformServices* platform, std::function<void()> scheduleFlush,
                std::function<void(const std::string&)> remind);

    ProgressView read();
    void increment(const std::string& key, double by);
    void set(const std::string& key, double value);
    void submitScore(const std::string& key, std::int64_t value, const std::optional<std::string>& details);
    void unlock(const std::string& key);

private:
    const Resolved& opts_;
    Api& api_;
    ProgressQueue& progress_;
    PlatformAccount& account_;
    PlatformServices* platform_;
    std::function<void()> scheduleFlush_;
    std::function<void(const std::string&)> remind_;
};
}  // namespace krtu::detail
