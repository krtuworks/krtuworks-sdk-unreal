#include "CrashesMaker.h"

#include <set>
#include <stdexcept>

#include "Bugs.h"
#include "CrashesBody.h"
#include "KrtuworksCore/Crypto.h"

namespace krtu::detail
{
namespace
{
constexpr int maxWaiting = 50;
constexpr int maxPerLaunch = 50;
constexpr std::int64_t sameMs = 60000;
constexpr std::size_t maxScreenshot = 5 * 1024 * 1024;

std::string sameKey(const CrashInput& in)
{
    const CrashFrame* top = nullptr;
    for (const auto& f : in.frames)
    {
        if (f.inApp.value_or(false))
        {
            top = &f;
            break;
        }
    }
    if (top == nullptr && !in.frames.empty()) top = &in.frames.front();
    std::string key = in.kind + "|" + in.type + "|" + in.message + "|";
    if (top != nullptr) key += top->function.value_or("") + "|" + top->file.value_or("") + ":" + std::to_string(top->line.value_or(0)) + "|" + top->moduleOffset.value_or("");
    return key;
}
}  // namespace

bool CrashesMaker::mediaWanted() const
{
    return context_.allowed() && context_.statsOn() && context_.settings().media;
}

bool CrashesMaker::admit(const CrashInput& in, std::int64_t now)
{
    const auto same = sameKey(in);
    std::lock_guard<std::mutex> lock(mutex_);
    for (auto it = seen_.begin(); it != seen_.end();)
    {
        if (it->second <= now) it = seen_.erase(it);
        else ++it;
    }
    if (seen_.count(same) != 0 || madeThisLaunch_ >= maxPerLaunch) return false;
    seen_[same] = now + sameMs;
    return true;
}

CrashBodyInput CrashesMaker::bodyInput(const CrashInput& in, const std::string& reportId, std::int64_t now, const CrashesCapture::Snapshot& history, bool statsOn)
{
    // A report made later carries the moment of the crash: its player (the call runs as of that moment), session, statistics choice
    // and level are those of then, never of whoever plays now.
    const auto& then = in.context;
    CrashBodyInput input;
    input.reportId = reportId;
    input.kind = in.kind;
    input.handled = in.handled;
    input.fatal = in.fatal || in.kind == "NATIVE";
    input.exceptionType = in.type;
    input.message = in.message;
    input.frames = in.frames;
    input.build = opts_.build;
    input.sessionId = then ? then->sessionId : context_.sessionId();
    input.occurredAt = then && !then->moment.createdAt.empty() ? then->moment.createdAt : isoFromMs(now);
    input.statsOn = statsOn;
    input.level = in.level ? in.level : (then ? then->level : context_.level());
    input.position = in.position;
    input.memory = launches_.memoryNow(now);
    input.breadcrumbs = history.breadcrumbs;
    input.log = history.log;
    return input;
}

Json CrashesMaker::record(const CrashInput& in, const CrashBodyInput& input, bool media, const CrashesCapture::Snapshot& history, std::int64_t now)
{
    auto waiting = Json::object({{"reportId", input.reportId}, {"madeAt", now}, {"body", crashbody::make(input, opts_)}});
    if (in.screenshot && media)
    {
        const auto type = BugReports::screenshotType(*in.screenshot);
        if (type && in.screenshot->size() <= maxScreenshot) waiting["screenshot"] = Json::object({{"bytes", base64(*in.screenshot)}, {"type", *type}});
    }
    if (!history.replay.empty())
    {
        auto frames = Json::array();
        for (const auto& f : history.replay) frames.push(f);
        waiting["replay"] = std::move(frames);
    }
    return waiting;
}

std::optional<std::string> CrashesMaker::report(const CrashInput& in)
{
    static const std::set<std::string> kinds{"EXCEPTION", "NATIVE", "HANG", "ASSERT"};
    if (kinds.count(in.kind) == 0) throw std::invalid_argument("kind is one of EXCEPTION, NATIVE, HANG, ASSERT");
    if (!context_.allowed()) return std::nullopt;
    const auto now = nowMs();
    if (!admit(in, now)) return std::nullopt;
    // Everything the report says of the moment is read now, before any wait on the store: a player who signs in
    // meanwhile lends it nothing (their session, level, statistics choice, history or frames).
    const auto& then = in.context;
    const auto who = context_.owner();
    const auto player = context_.subject();
    const bool statsOn = then ? then->statistics : context_.statsOn();
    const bool media = statsOn && context_.settings().media;
    const auto reportId = uuidV4();
    const auto history = capture_.snapshot(who, media, now);
    const auto input = bodyInput(in, reportId, now, history, statsOn);
    if (queue_.count(who) >= maxWaiting) return std::nullopt;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        ++madeThisLaunch_;
    }
    queue_.add(who, reportId, record(in, input, media, history, now));
    fixed_.keepRecord(player);
    return reportId;
}
}  // namespace krtu::detail
