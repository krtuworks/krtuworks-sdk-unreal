#include "CrashesCapture.h"

#include <algorithm>

#include "Bugs.h"
#include "KrtuworksCore/Crypto.h"
#include "Text.h"

namespace krtu::detail
{
namespace
{
constexpr std::size_t maxBreadcrumbs = 100;
constexpr std::size_t maxBreadcrumbData = 1000;
constexpr std::size_t logRingBytes = 65536;
constexpr std::size_t maxLogLine = 1000;
constexpr int replaySeconds = 15;
constexpr std::size_t maxReplayFrame = 512 * 1024;
}  // namespace

bool CrashesCapture::frameFresh(std::int64_t takenMs, std::int64_t now)
{
    return takenMs > now - replaySeconds * 1000LL && takenMs <= now;
}

void CrashesCapture::noteEvent(const WireEvent& event)
{
    auto entry = Json::object({{"at", event.createdAt}, {"type", event.type}});
    if (event.data && event.data->dump().size() <= maxBreadcrumbData) entry["data"] = *event.data;
    const auto who = context_.owner();
    std::lock_guard<std::mutex> lock(mutex_);
    events_.push_back(NotedEvent{who, std::move(entry)});
    if (events_.size() > maxBreadcrumbs) events_.erase(events_.begin());
}

void CrashesCapture::log(const std::string& message)
{
    const auto line = isoNow() + " " + clipText(message, maxLogLine);
    const auto who = context_.owner();
    std::lock_guard<std::mutex> lock(mutex_);
    logLines_.push_back(NotedLine{who, line});
    logBytes_ += line.size() + 1;
    while (logBytes_ > logRingBytes && !logLines_.empty())
    {
        logBytes_ -= logLines_.front().line.size() + 1;
        logLines_.erase(logLines_.begin());
    }
}

void CrashesCapture::addFrame(const std::string& image, bool wanted, int framesPerSecond)
{
    if (image.empty() || image.size() > maxReplayFrame || !BugReports::screenshotType(image)) return;
    const auto who = context_.owner();
    std::lock_guard<std::mutex> lock(mutex_);
    if (!wanted || ended_)
    {
        frames_.clear();
        return;
    }
    // Another player's frames and frames older than the ring's seconds never stay.
    const auto now = nowMs();
    frames_.erase(std::remove_if(frames_.begin(), frames_.end(), [&who, now](const Frame& f) { return f.owner != who || !frameFresh(f.takenMs, now); }), frames_.end());
    frames_.push_back(Frame{who, now, isoNow(), image});
    const auto keep = static_cast<std::size_t>(replaySeconds * (std::max)(1, framesPerSecond));
    while (frames_.size() > keep) frames_.pop_front();
}

CrashesCapture::Snapshot CrashesCapture::snapshot(const std::string& who, bool withFrames, std::int64_t now)
{
    Snapshot out;
    std::lock_guard<std::mutex> lock(mutex_);
    for (const auto& e : events_)
        if (e.owner == who) out.breadcrumbs.push_back(e.entry);
    for (const auto& l : logLines_)
        if (l.owner == who) out.log += (out.log.empty() ? "" : "\n") + l.line;
    // The frames before the crash are this player's own, of its last seconds.
    if (withFrames)
        for (const auto& f : frames_)
            if (f.owner == who && frameFresh(f.takenMs, now)) out.replay.push_back(Json::object({{"at", f.at}, {"image", base64(f.image)}}));
    return out;
}

void CrashesCapture::clearFrames()
{
    std::lock_guard<std::mutex> lock(mutex_);
    frames_.clear();
}

void CrashesCapture::end()
{
    std::lock_guard<std::mutex> lock(mutex_);
    ended_ = true;
    frames_.clear();
}

void CrashesCapture::move(const std::string& from, const std::string& to)
{
    std::lock_guard<std::mutex> lock(mutex_);
    for (auto& e : events_)
        if (e.owner == from) e.owner = to;
    for (auto& l : logLines_)
        if (l.owner == from) l.owner = to;
    for (auto& f : frames_)
        if (f.owner == from) f.owner = to;
}

void CrashesCapture::drop(const std::string& owner)
{
    std::lock_guard<std::mutex> lock(mutex_);
    events_.erase(std::remove_if(events_.begin(), events_.end(), [&owner](const NotedEvent& e) { return e.owner == owner; }), events_.end());
    logLines_.erase(std::remove_if(logLines_.begin(), logLines_.end(), [&owner](const NotedLine& l) { return l.owner == owner; }), logLines_.end());
    frames_.erase(std::remove_if(frames_.begin(), frames_.end(), [&owner](const Frame& f) { return f.owner == owner; }), frames_.end());
    logBytes_ = 0;
    for (const auto& l : logLines_) logBytes_ += l.line.size() + 1;
}
}  // namespace krtu::detail
