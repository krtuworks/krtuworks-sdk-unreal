#include "Flusher.h"

namespace krtu::detail
{
namespace
{
constexpr std::int64_t flusherEveryMs = 30000;
constexpr std::int64_t flusherSoonMs = 2000;
constexpr std::int64_t flusherNever = (std::numeric_limits<std::int64_t>::max)();
}  // namespace

Flusher::Flusher(std::function<std::int64_t()> uptimeMs, ProgressQueue& progress, CrashReports& crashes, BugReports& bugs, EventQueue& events, Announcements& announcements, RemoteConfig& config,
                 std::function<void(const std::map<std::string, double>&)> mirrorStats, std::function<void(const std::string&)> remind)
    : uptimeMs_(std::move(uptimeMs)),
      progress_(progress),
      crashes_(crashes),
      bugs_(bugs),
      events_(events),
      announcements_(announcements),
      config_(config),
      mirrorStats_(std::move(mirrorStats)),
      remind_(std::move(remind))
{
}

void Flusher::begin()
{
    lastAt_.store(uptimeMs_());
}

SendResult Flusher::flush()
{
    return flushing_.run([this] { return flushOnce(); });
}

SendResult Flusher::flushOnce()
{
    lastAt_.store(uptimeMs_());
    soonAt_.store(flusherNever);
    quietly([this] { remind_("play_time"); });
    SendResult result;
    result.progress = progress_.flush();
    quietly([this, &result] { mirrorStats_(result.progress.values); });
    const auto off = config_.switchForBuild();
    if (off && off->mode == "ALL")
    {
        result.crashes.stoppedBy = "switched_off";
        result.bugs.stoppedBy = "switched_off";
        result.events.stoppedBy = "switched_off";
    }
    else
    {
        result.crashes = crashes_.flush();
        result.bugs = bugs_.flush();
        result.events = events_.flush(config_.moduleOn("errors"));
        result.announcements = announcements_.flush();
    }
    return result;
}

void Flusher::scheduleSoon()
{
    const auto at = uptimeMs_() + flusherSoonMs;
    auto current = soonAt_.load();
    while (at < current && !soonAt_.compare_exchange_weak(current, at))
    {
    }
}

bool Flusher::due(std::int64_t uptimeMs) const
{
    return uptimeMs >= soonAt_.load() || uptimeMs - lastAt_.load() >= flusherEveryMs;
}
}  // namespace krtu::detail
