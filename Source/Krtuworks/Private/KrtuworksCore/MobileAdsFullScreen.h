#pragma once

#include <atomic>
#include <chrono>
#include <cstdint>

namespace krtu::detail
{
/// The one full-screen slot: a full-screen, app-open or rewarded ad is never shown while another is on screen; and the app-open ad's pauses.
class AdsFullScreen
{
public:
    /// Enters (true) or refuses (false) the one full-screen slot.
    bool enterFullScreen();
    void leaveFullScreen();
    void setAppOpenTimes(std::chrono::milliseconds cooldown, std::chrono::milliseconds quiet);
    /// Whether an app-open ad must still wait: after the last full-screen ad ended, or after the last time one was asked for.
    bool appOpenCoolingDown(std::int64_t nowMs) const;
    void markAppOpenAsked(std::int64_t nowMs);

private:
    std::atomic<bool> fullScreenBusy_{false};
    std::atomic<std::int64_t> lastFullScreenEndMs_{0};
    std::atomic<std::int64_t> lastAppOpenAskMs_{0};
    std::atomic<std::int64_t> appOpenCooldownMs_{30000};
    std::atomic<std::int64_t> appOpenQuietMs_{10000};
};
}  // namespace krtu::detail
