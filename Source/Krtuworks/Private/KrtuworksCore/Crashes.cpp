#include "Crashes.h"

#include <algorithm>

namespace krtu::detail
{
namespace
{
CrashesContext contextOf(std::function<std::string()> owner, std::function<std::optional<std::string>()> subject, std::function<std::optional<std::string>()> sessionId,
    std::function<bool()> allowed, std::function<bool()> statsOn, std::function<CrashSettings()> settings, std::function<std::optional<std::string>()> level,
    std::function<bool(const std::string& who, const CrashIssueView&)> fixedTold, std::function<void(const CrashedLastTime&)> lateTold)
{
    CrashesContext context;
    context.owner = std::move(owner);
    context.subject = std::move(subject);
    context.sessionId = std::move(sessionId);
    context.allowed = std::move(allowed);
    context.statsOn = std::move(statsOn);
    context.settings = std::move(settings);
    context.level = std::move(level);
    context.fixedTold = std::move(fixedTold);
    context.lateTold = std::move(lateTold);
    return context;
}
}  // namespace

CrashReports::CrashReports(const Resolved& opts, KeyValueStore& store, Api& api, std::function<std::string()> owner, std::function<std::optional<std::string>()> subject,
                           std::function<std::optional<std::string>()> sessionId, std::function<bool()> allowed, std::function<bool()> statsOn,
                           std::function<CrashSettings()> settings, std::function<std::optional<std::string>()> level,
                           std::function<bool(const std::string& who, const CrashIssueView&)> fixedTold, std::function<void(const CrashedLastTime&)> lateTold)
    : context_(contextOf(std::move(owner), std::move(subject), std::move(sessionId), std::move(allowed), std::move(statsOn), std::move(settings), std::move(level),
          std::move(fixedTold), std::move(lateTold))),
      queue_(opts, store),
      capture_(context_),
      fixed_(opts, store, api, context_),
      launches_(opts, store, context_, queue_, fixed_),
      maker_(opts, context_, queue_, capture_, launches_, fixed_),
      sender_(api, context_, queue_)
{
}

void CrashReports::start()
{
    launches_.start();
}

void CrashReports::end()
{
    if (launches_.end()) capture_.end();
}

void CrashReports::tick()
{
    if (!launches_.tick()) return;
    if (!mediaWanted()) capture_.clearFrames();
}

void CrashReports::setForeground(bool foreground)
{
    launches_.setForeground(foreground);
}

void CrashReports::noteMemory(const CrashMemory& memory)
{
    launches_.noteMemory(memory);
}

void CrashReports::noteEvent(const WireEvent& event)
{
    capture_.noteEvent(event);
}

void CrashReports::log(const std::string& message)
{
    capture_.log(message);
}

void CrashReports::addFrame(const std::string& image)
{
    capture_.addFrame(image, mediaWanted(), (std::max)(1, context_.settings().framesPerSecond));
}

bool CrashReports::mediaWanted() const
{
    return maker_.mediaWanted();
}

std::optional<std::string> CrashReports::report(const CrashInput& input)
{
    return maker_.report(input);
}

std::optional<CrashedLastTime> CrashReports::crashedLastTime() const
{
    return launches_.crashedLastTime();
}

int CrashReports::waiting()
{
    return queue_.count(context_.owner());
}

void CrashReports::move(const std::string& from, const std::string& to)
{
    if (from == to) return;
    capture_.move(from, to);
    queue_.move(from, to);
}

void CrashReports::drop(const std::string& owner)
{
    capture_.drop(owner);
    allOf({[&] { queue_.drop(owner); }, [&] { fixed_.drop(owner); }});
}

CrashFlushResult CrashReports::flush()
{
    return sender_.flush();
}

void CrashReports::resetBackoff()
{
    sender_.resetBackoff();
}

std::vector<CrashIssueView> CrashReports::mine()
{
    return fixed_.mine();
}

void CrashReports::checkFixed()
{
    fixed_.checkFixed();
}
}  // namespace krtu::detail
