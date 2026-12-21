#include "CrashesLaunches.h"

#include <algorithm>

#include "CrashesBody.h"

namespace krtu::detail
{
namespace
{
constexpr std::int64_t beatMs = 5000;
constexpr std::int64_t deadAfterMs = 30000;
/// A launch that ends counts as out of memory when the last low-memory warning came this shortly before its last beat.
constexpr std::int64_t lowMemoryMs = 60000;
constexpr std::int64_t earlyMs = 30000;
constexpr std::int64_t loopWindowMs = 10 * 60000;
}  // namespace

CrashesLaunches::CrashesLaunches(const Resolved& opts, KeyValueStore& store, const CrashesContext& context, CrashesQueue& queue, CrashesFixed& fixed)
    : opts_(opts), store_(store), context_(context), queue_(queue), fixed_(fixed)
{
    const auto now = nowMs();
    launch_.id = uuidV4();
    launch_.owner = anonOwner;
    launch_.build = opts.build;
    launch_.startedAt = now;
    launch_.beatAt = now;
}

std::string CrashesLaunches::prefix() const
{
    return "krtu:" + opts_.clientId + ":launch:";
}

std::string CrashesLaunches::loopKey() const
{
    return "krtu:" + opts_.clientId + ":crashLoop";
}

CrashJudgement CrashesLaunches::judge(const std::vector<CrashLaunch>& launches, std::int64_t now, const std::vector<std::int64_t>& earlierEnds)
{
    CrashJudgement out;
    for (const auto& l : launches)
        if (now - l.beatAt > deadAfterMs) out.dead.push_back(l);
    std::sort(out.dead.begin(), out.dead.end(), [](const CrashLaunch& a, const CrashLaunch& b) { return a.beatAt < b.beatAt; });
    for (const auto& l : out.dead)
    {
        if (!l.foreground) continue;
        out.crashed.push_back(l);
        if (l.lowMemoryAt && l.beatAt - *l.lowMemoryAt <= lowMemoryMs) out.oom.push_back(l);
    }
    std::vector<std::int64_t> ends;
    for (const auto t : earlierEnds)
        if (now - t < loopWindowMs) ends.push_back(t);
    for (const auto& l : out.crashed)
    {
        if (l.beatAt - l.startedAt < earlyMs) ends.push_back(l.beatAt);
        else ends.clear();
    }
    if (ends.size() > 5) ends.erase(ends.begin(), ends.end() - 5);
    out.crashLoop = ends.size() >= 2;
    out.ends = std::move(ends);
    return out;
}

void CrashesLaunches::start()
{
    quietly([this] { judgeEarlier(); });
    quietly([this] { beat(); });
}

bool CrashesLaunches::end()
{
    std::string id;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (ended_) return false;
        ended_ = true;
        id = launch_.id;
    }
    store_.remove(prefix() + id);
    store_.remove(loopKey());
    return true;
}

void CrashesLaunches::beat()
{
    const auto who = context_.owner();
    const auto session = context_.sessionId();
    CrashLaunch copy;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (ended_) return;
        launch_.owner = who;
        launch_.sessionId = session;
        launch_.beatAt = nowMs();
        copy = launch_;
    }
    putJson(store_, prefix() + copy.id, copy.toJson());
}

bool CrashesLaunches::tick()
{
    bool due = false;
    bool clearLoop = false;
    bool recheck = false;
    const auto now = nowMs();
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (ended_) return false;
        due = now - launch_.beatAt >= beatMs;
        // A launch seen alive at the start has had its time: it is judged again, once, before the loop memory is cleared.
        if (recheckAt_ != 0 && now >= recheckAt_)
        {
            recheckAt_ = 0;
            recheck = true;
        }
        // Past its first seconds this launch is no early end: earlier early ends no longer make a loop.
        if (!loopCleared_ && recheckAt_ == 0 && !recheck && now - launch_.startedAt > earlyMs)
        {
            loopCleared_ = true;
            clearLoop = true;
        }
    }
    if (due) quietly([this] { beat(); });
    if (recheck) quietly([this] { judgeEarlier(true); });
    if (clearLoop) store_.remove(loopKey());
    return true;
}

void CrashesLaunches::setForeground(bool foreground)
{
    {
        std::lock_guard<std::mutex> lock(mutex_);
        launch_.foreground = foreground;
    }
    quietly([this] { beat(); });
}

void CrashesLaunches::noteMemory(const CrashMemory& memory)
{
    bool urgent = false;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (memory.usedMb) launch_.usedMb = memory.usedMb;
        if (memory.availableMb) launch_.availableMb = memory.availableMb;
        if (memory.lowMemory)
        {
            const auto now = nowMs();
            // Every warning moves the time; only one that comes after a quiet while is worth a write of its own.
            urgent = !launch_.lowMemoryAt || now - *launch_.lowMemoryAt >= beatMs;
            launch_.lowMemoryAt = now;
        }
    }
    // The evidence reaches the device at once: the launch may not live to the next beat.
    if (urgent) quietly([this] { beat(); });
}

CrashMemory CrashesLaunches::memoryNow(std::int64_t now)
{
    std::lock_guard<std::mutex> lock(mutex_);
    CrashMemory memory;
    memory.usedMb = launch_.usedMb;
    memory.availableMb = launch_.availableMb;
    memory.lowMemory = launch_.lowMemoryAt && now - *launch_.lowMemoryAt <= lowMemoryMs;
    return memory;
}

std::optional<CrashedLastTime> CrashesLaunches::crashedLastTime() const
{
    std::lock_guard<std::mutex> lock(mutex_);
    return lastTime_;
}

// ── How earlier launches ended ──────────────────────────────────────────

std::string CrashesLaunches::reportOom(const CrashLaunch& launch, bool late)
{
    const auto id = uuidV4();
    CrashBodyInput input;
    input.reportId = id;
    input.kind = "OOM";
    input.handled = false;
    input.fatal = true;
    input.exceptionType = "OutOfMemory";
    input.message = "The app ended with its memory low";
    input.build = launch.build;
    input.sessionId = launch.sessionId;
    input.occurredAt = isoFromMs(launch.beatAt);
    CrashMemory memory;
    memory.usedMb = launch.usedMb;
    memory.availableMb = launch.availableMb;
    memory.lowMemory = true;
    input.memory = memory;
    input.statsOn = false;
    // Nobody played in a launch judged at the start: its report goes to the first player. Judged later, someone may play already, and the queue of no one is not moved again.
    queue_.add(late && launch.owner == anonOwner ? context_.owner() : launch.owner, id, Json::object({{"reportId", id}, {"madeAt", nowMs()}, {"body", crashbody::make(input, opts_)}}));
    return id;
}

void CrashesLaunches::rememberEnds(const CrashJudgement& judged)
{
    if (judged.ends.empty())
    {
        store_.remove(loopKey());
        return;
    }
    auto ends = Json::array();
    for (const auto t : judged.ends) ends.push(t);
    putJson(store_, loopKey(), Json::object({{"ends", ends}}));
}

void CrashesLaunches::tellLastTime(const CrashJudgement& judged, const std::optional<std::string>& oomReportId, bool late)
{
    if (judged.crashed.empty()) return;
    const auto& last = judged.crashed.back();
    CrashedLastTime told;
    told.at = isoFromMs(last.beatAt);
    told.build = last.build;
    if (std::any_of(judged.oom.begin(), judged.oom.end(), [&last](const CrashLaunch& l) { return l.id == last.id; })) told.reportId = oomReportId;
    told.crashLoop = judged.crashLoop;
    if (last.owner != anonOwner) told.subject = last.owner;
    told.sessionId = last.sessionId;
    told.late = late;
    {
        std::lock_guard<std::mutex> guard(mutex_);
        // A crash known at the start stays what `crashedLastTime` says: a later one is told only when there was none.
        if (!late || !lastTime_) lastTime_ = told;
    }
    // Told to the game after the lock is let go: its handler may ask for `crashedLastTime`.
    if (late && context_.lateTold) quietly([this, &told] { context_.lateTold(told); });
}

void CrashesLaunches::judgeEarlier(bool late)
{
    const auto lock = NamedLocks::take(prefix() + "lock", store_);
    std::string ownId;
    {
        std::lock_guard<std::mutex> guard(mutex_);
        ownId = launch_.id;
    }
    std::vector<CrashLaunch> launches;
    for (const auto& key : store_.keys(prefix()))
    {
        const auto json = getJson(store_, key);
        auto l = json ? CrashLaunch::fromJson(*json) : std::nullopt;
        // A marker that cannot be read (not JSON, no id or beat) is dropped: it says nothing of how a launch ended.
        if (!l) store_.remove(key);
        else if (l->id != ownId) launches.push_back(std::move(*l));
    }
    if (late)
    {
        std::lock_guard<std::mutex> guard(mutex_);
        launches.erase(std::remove_if(launches.begin(), launches.end(), [this](const CrashLaunch& l) { return watching_.count(l.id) == 0; }), launches.end());
    }
    std::vector<std::int64_t> earlier;
    if (const auto kept = getJson(store_, loopKey()))
        for (const auto& t : (*kept)["ends"].items())
            if (t.isInteger()) earlier.push_back(t.asInt());
    const auto judged = judge(launches, nowMs(), earlier);
    if (!late)
    {
        // A launch that was seen alive a moment ago may be a crash that has not aged enough yet: it is judged again when its time is up.
        std::int64_t newest = 0;
        std::set<std::string> alive;
        for (const auto& l : launches)
        {
            if (std::any_of(judged.dead.begin(), judged.dead.end(), [&l](const CrashLaunch& d) { return d.id == l.id; })) continue;
            alive.insert(l.id);
            newest = (std::max)(newest, l.beatAt);
        }
        std::lock_guard<std::mutex> guard(mutex_);
        watching_ = std::move(alive);
        recheckAt_ = watching_.empty() ? 0 : newest + deadAfterMs + 1000;
    }
    std::optional<std::string> reportId;
    for (const auto& l : judged.oom)
    {
        if (!context_.allowed()) break;
        reportId = reportOom(l, late);
    }
    // A player whose launch ended in front of them hears of its fix too (an out-of-memory report, the engine's crash reporter, a dump).
    for (const auto& l : judged.crashed) fixed_.keepRecord(l.owner == anonOwner ? std::nullopt : std::optional<std::string>(l.owner));
    for (const auto& l : judged.dead) store_.remove(prefix() + l.id);
    rememberEnds(judged);
    tellLastTime(judged, reportId, late);
}
}  // namespace krtu::detail
