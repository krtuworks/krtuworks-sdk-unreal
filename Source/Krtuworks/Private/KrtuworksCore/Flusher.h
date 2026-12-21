#pragma once

#include <atomic>
#include <cstdint>
#include <functional>
#include <limits>
#include <map>
#include <string>

#include "Announcements.h"
#include "Bugs.h"
#include "Crashes.h"
#include "Events.h"
#include "Progress.h"
#include "RemoteConfig.h"

namespace krtu::detail
{
/// The sending of what the player made: progress first, then (unless the owner switched this build off) crashes, bug
/// reports, events and announcements. One send at a time (`flushing_`, whose own mutex is a leaf): callers that come
/// while one runs wait for it and get its result. When the next send is due is two atomics (`soonAt_`, `lastAt_`).
class Flusher
{
public:
    /// `uptimeMs` is the client's clock; `mirrorStats` is told the stat values the server answered; `remind` hears the play-time reminder.
    Flusher(std::function<std::int64_t()> uptimeMs, ProgressQueue& progress, CrashReports& crashes, BugReports& bugs, EventQueue& events, Announcements& announcements, RemoteConfig& config,
            std::function<void(const std::map<std::string, double>&)> mirrorStats, std::function<void(const std::string&)> remind);

    /// The first beat counts from now.
    void begin();
    SendResult flush();
    /// A send soon (after a short wait that lets what the app does next ride along).
    void scheduleSoon();
    /// A scheduled send or the regular one is due at `uptimeMs`.
    bool due(std::int64_t uptimeMs) const;

private:
    SendResult flushOnce();

    std::function<std::int64_t()> uptimeMs_;
    ProgressQueue& progress_;
    CrashReports& crashes_;
    BugReports& bugs_;
    EventQueue& events_;
    Announcements& announcements_;
    RemoteConfig& config_;
    std::function<void(const std::map<std::string, double>&)> mirrorStats_;
    std::function<void(const std::string&)> remind_;
    std::atomic<std::int64_t> soonAt_{(std::numeric_limits<std::int64_t>::max)()};
    std::atomic<std::int64_t> lastAt_{0};
    SingleFlight<SendResult> flushing_;
};
}  // namespace krtu::detail
