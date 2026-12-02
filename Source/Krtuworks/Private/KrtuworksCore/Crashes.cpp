#include "Crashes.h"

#include <algorithm>
#include <cmath>
#include <set>
#include <stdexcept>
#include <utility>

#include "Bugs.h"
#include "KrtuworksCore/Crypto.h"

namespace krtu::detail
{
namespace
{
constexpr int crashMaxWaiting = 50;
constexpr int crashMaxPerLaunch = 50;
constexpr std::int64_t crashSameMs = 60000;
constexpr std::size_t crashMaxFrames = 100;
constexpr std::size_t crashFramesBytes = 80000;
constexpr std::size_t crashMaxMessage = 2000;
constexpr std::size_t crashBreadcrumbs = 100;
constexpr std::size_t crashBreadcrumbData = 1000;
constexpr std::size_t crashBreadcrumbsBytes = 60000;
constexpr std::size_t crashLogRingBytes = 65536;
constexpr std::size_t crashLogBytes = 60000;
/// The body's log as written into JSON (control characters take six bytes each) stays under this, so the whole body stays under the server's 256 KiB.
constexpr std::size_t crashLogBodyBytes = 100000;
constexpr std::size_t crashLogLine = 1000;
constexpr std::int64_t crashRetryMs = 60000;
constexpr std::int64_t crashBeatMs = 5000;
constexpr std::int64_t crashDeadAfterMs = 30000;
/// A launch that ends counts as out of memory when the last low-memory warning came this shortly before its last beat.
constexpr std::int64_t crashLowMemoryMs = 60000;
constexpr std::int64_t crashEarlyMs = 30000;
constexpr std::int64_t crashLoopWindowMs = 10 * 60000;
constexpr int crashReplaySeconds = 15;
constexpr std::size_t crashMaxReplayFrame = 512 * 1024;
constexpr std::size_t crashMaxScreenshot = 5 * 1024 * 1024;
constexpr std::size_t crashToldKept = 200;

std::string crashCut(const std::string& text, std::size_t limit)
{
    if (text.size() <= limit) return text;
    std::size_t end = limit;
    while (end > 0 && (static_cast<unsigned char>(text[end]) & 0xC0) == 0x80) --end;
    return text.substr(0, end);
}

std::optional<std::string> crashText(const std::optional<std::string>& value, std::size_t units)
{
    if (!value) return std::nullopt;
    const auto trimmed = trimSpace(*value);
    if (trimmed.empty()) return std::nullopt;
    return firstUnits(trimmed, units);
}

bool crashHexOffset(const std::string& text)
{
    if (text.size() < 3 || text.size() > 18 || text[0] != '0' || (text[1] != 'x' && text[1] != 'X')) return false;
    for (std::size_t i = 2; i < text.size(); ++i)
    {
        const char c = text[i];
        if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F'))) return false;
    }
    return true;
}

Json crashFrameJson(const CrashFrame& f)
{
    auto json = Json::object();
    if (const auto v = crashText(f.function, 500)) json["function"] = *v;
    if (const auto v = crashText(f.module, 300)) json["module"] = *v;
    if (const auto v = crashText(f.file, 500)) json["file"] = *v;
    if (f.line && *f.line >= 0 && *f.line <= 10000000) json["line"] = *f.line;
    if (f.column && *f.column >= 0 && *f.column <= 10000000) json["column"] = *f.column;
    if (f.inApp) json["inApp"] = *f.inApp;
    if (f.moduleOffset && crashHexOffset(*f.moduleOffset)) json["moduleOffset"] = *f.moduleOffset;
    return json;
}

/// The size of a JSON array of items of these sizes.
std::size_t crashArrayBytes(const std::vector<std::size_t>& sizes, std::size_t from, std::size_t to)
{
    if (from >= to) return 2;
    std::size_t total = 2 + (to - from - 1);
    for (std::size_t i = from; i < to; ++i) total += sizes[i];
    return total;
}

/// The newest items that fit `bytes`: drops from the front.
std::vector<Json> crashFitNewest(const std::vector<Json>& items, std::size_t bytes)
{
    std::vector<std::size_t> sizes;
    for (const auto& item : items) sizes.push_back(item.dump().size());
    std::size_t from = 0;
    while (from < items.size() && crashArrayBytes(sizes, from, items.size()) > bytes) ++from;
    return std::vector<Json>(items.begin() + static_cast<std::ptrdiff_t>(from), items.end());
}

/// The top frames that fit: drops from the bottom.
std::vector<Json> crashFitTop(const std::vector<CrashFrame>& frames)
{
    std::vector<Json> items;
    for (std::size_t i = 0; i < frames.size() && i < crashMaxFrames; ++i) items.push_back(crashFrameJson(frames[i]));
    std::vector<std::size_t> sizes;
    for (const auto& item : items) sizes.push_back(item.dump().size());
    std::size_t to = items.size();
    while (to > 0 && crashArrayBytes(sizes, 0, to) > crashFramesBytes) --to;
    items.resize(to);
    return items;
}

/// The newest lines that fit; a log is cut at line starts.
std::string crashFitLog(std::string log)
{
    while (!log.empty() && (log.size() > crashLogBytes || Json(log).dump().size() > crashLogBodyBytes))
    {
        const auto cut = log.find('\n');
        log = cut == std::string::npos ? std::string() : log.substr(cut + 1);
    }
    return log;
}

bool crashReportRefused(const Error& e)
{
    if (e.waitsForLater()) return false;
    return e.status() == 400 || e.status() == 413 || e.code() == "report_id_reused";
}

bool crashFileRefused(const Error& e)
{
    if (e.waitsForLater() || e.code() == "app_transferring") return false;
    const int s = e.status();
    return s == 400 || s == 404 || s == 409 || s == 411 || s == 413 || s == 415;
}

std::int64_t crashWaitMs(const Error& e)
{
    if (e.retryAfter()) return static_cast<std::int64_t>(*e.retryAfter() * 1000);
    if (e.waiting()) return queueLongWaitMs;
    return crashRetryMs;
}

std::string crashSameKey(const CrashInput& in)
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

Json CrashLaunch::toJson() const
{
    auto json = Json::object({{"id", id}, {"owner", owner}, {"build", build}, {"startedAt", startedAt}, {"beatAt", beatAt}, {"foreground", foreground}});
    if (sessionId) json["sessionId"] = *sessionId;
    if (lowMemoryAt) json["lowMemoryAt"] = *lowMemoryAt;
    if (usedMb) json["usedMb"] = *usedMb;
    if (availableMb) json["availableMb"] = *availableMb;
    return json;
}

std::optional<CrashLaunch> CrashLaunch::fromJson(const Json& json)
{
    if (!json.isObject() || !json.getString("id") || !json.getInt("beatAt")) return std::nullopt;
    CrashLaunch l;
    l.id = *json.getString("id");
    l.owner = json.getString("owner").value_or(anonOwner);
    l.build = json.getString("build").value_or("");
    l.sessionId = json.getString("sessionId");
    l.startedAt = json.getInt("startedAt").value_or(0);
    l.beatAt = *json.getInt("beatAt");
    l.foreground = json.getBool("foreground").value_or(false);
    l.lowMemoryAt = json.getInt("lowMemoryAt");
    if (const auto v = json.getInt("usedMb")) l.usedMb = static_cast<int>(*v);
    if (const auto v = json.getInt("availableMb")) l.availableMb = static_cast<int>(*v);
    return l;
}

CrashReports::CrashReports(const Resolved& opts, KeyValueStore& store, Api& api, std::function<std::string()> owner, std::function<std::optional<std::string>()> subject,
                           std::function<std::optional<std::string>()> sessionId, std::function<bool()> allowed, std::function<bool()> statsOn,
                           std::function<CrashSettings()> settings, std::function<std::optional<std::string>()> level,
                           std::function<bool(const std::string& who, const CrashIssueView&)> fixedTold)
    : opts_(opts),
      store_(store),
      api_(api),
      owner_(std::move(owner)),
      subject_(std::move(subject)),
      sessionId_(std::move(sessionId)),
      allowed_(std::move(allowed)),
      statsOn_(std::move(statsOn)),
      settings_(std::move(settings)),
      level_(std::move(level)),
      fixedTold_(std::move(fixedTold))
{
    const auto now = nowMs();
    launch_.id = uuidV4();
    launch_.owner = anonOwner;
    launch_.build = opts.build;
    launch_.startedAt = now;
    launch_.beatAt = now;
}

std::string CrashReports::prefix(const std::string& who) const
{
    return "krtu:" + opts_.clientId + ":crashes:" + who + ":";
}

std::string CrashReports::launchPrefix() const
{
    return "krtu:" + opts_.clientId + ":launch:";
}

std::string CrashReports::loopKey() const
{
    return "krtu:" + opts_.clientId + ":crashLoop";
}

std::string CrashReports::fixedKey(const std::string& who) const
{
    return "krtu:" + opts_.clientId + ":crashesFixed:" + who;
}

Json CrashReports::crashBody(const CrashBodyInput& in, const Resolved& opts)
{
    const auto frames = crashFitTop(in.frames);
    std::vector<Json> crumbs;
    if (in.statsOn)
    {
        const auto start = in.breadcrumbs.size() > crashBreadcrumbs ? in.breadcrumbs.size() - crashBreadcrumbs : 0;
        crumbs = crashFitNewest(std::vector<Json>(in.breadcrumbs.begin() + static_cast<std::ptrdiff_t>(start), in.breadcrumbs.end()), crashBreadcrumbsBytes);
    }
    const auto log = in.statsOn ? crashFitLog(in.log) : std::string();
    std::optional<std::string> level;
    if (in.statsOn && in.level)
    {
        const auto trimmed = trimSpace(*in.level);
        if (!trimmed.empty()) level = firstUnits(trimmed, 200);
    }
    const auto exceptionType = in.exceptionType.empty() ? std::string() : firstUnits(in.exceptionType, 200);
    const auto message = in.message.empty() ? std::string() : firstUnits(in.message, crashMaxMessage);

    auto body = Json::object({{"reportId", in.reportId}, {"kind", in.kind}, {"handled", in.handled}, {"fatal", in.fatal}});
    if (!exceptionType.empty()) body["exceptionType"] = exceptionType;
    // An exception that names nothing at all is still a crash: the server needs one of them.
    if (!message.empty()) body["message"] = message;
    else if (exceptionType.empty() && frames.empty() && in.kind == "EXCEPTION") body["message"] = "Unknown error";
    if (!frames.empty())
    {
        auto list = Json::array();
        for (const auto& f : frames) list.push(f);
        body["frames"] = std::move(list);
    }
    body["platform"] = opts.platform;
    body["build"] = in.build;
    if (in.sessionId) body["sessionId"] = *in.sessionId;
    body["occurredAt"] = in.occurredAt;
    if (opts.device)
    {
        auto device = opts.device->toJson();
        if (!device.empty()) body["device"] = std::move(device);
    }
    if (in.memory)
    {
        auto memory = Json::object();
        if (in.memory->usedMb) memory["usedMb"] = *in.memory->usedMb;
        if (in.memory->availableMb) memory["availableMb"] = *in.memory->availableMb;
        memory["lowMemory"] = in.memory->lowMemory;
        if (in.memory->usedMb || in.memory->availableMb || in.memory->lowMemory) body["memory"] = std::move(memory);
    }
    if (opts.locale && !opts.locale->empty()) body["locale"] = *opts.locale;
    if (level) body["level"] = *level;
    const auto& p = in.position;
    if (in.statsOn && p && !p->area.empty() && utf16Length(p->area) <= 100 && std::isfinite(p->x) && std::isfinite(p->y) && std::fabs(p->x) <= 1e9 && std::fabs(p->y) <= 1e9)
    {
        auto position = Json::object({{"area", p->area}, {"x", p->x}, {"y", p->y}});
        if (p->z && std::isfinite(*p->z) && std::fabs(*p->z) <= 1e9) position["z"] = *p->z;
        body["position"] = std::move(position);
    }
    if (!crumbs.empty())
    {
        auto list = Json::array();
        for (const auto& c : crumbs) list.push(c);
        body["breadcrumbs"] = std::move(list);
    }
    if (!log.empty()) body["log"] = log;
    return body;
}

CrashReports::Fixed CrashReports::newlyFixed(const std::vector<CrashIssueView>& issues, const std::optional<std::vector<std::string>>& told)
{
    std::vector<std::string> fixedIds;
    for (const auto& i : issues)
        if (i.status == "RESOLVED") fixedIds.push_back(i.id);
    Fixed out;
    if (!told)
    {
        out.told.assign(fixedIds.begin(), fixedIds.begin() + static_cast<std::ptrdiff_t>((std::min)(fixedIds.size(), crashToldKept)));
        return out;
    }
    const std::set<std::string> seen(told->begin(), told->end());
    for (const auto& i : issues)
        if (i.status == "RESOLVED" && seen.count(i.id) == 0) out.fixed.push_back(i);
    std::set<std::string> added;
    for (const auto& id : fixedIds)
        if (out.told.size() < crashToldKept && added.insert(id).second) out.told.push_back(id);
    for (const auto& id : *told)
        if (out.told.size() < crashToldKept && added.insert(id).second) out.told.push_back(id);
    return out;
}

CrashJudgement CrashReports::judge(const std::vector<CrashLaunch>& launches, std::int64_t now, const std::vector<std::int64_t>& earlierEnds)
{
    CrashJudgement out;
    for (const auto& l : launches)
        if (now - l.beatAt > crashDeadAfterMs) out.dead.push_back(l);
    std::sort(out.dead.begin(), out.dead.end(), [](const CrashLaunch& a, const CrashLaunch& b) { return a.beatAt < b.beatAt; });
    for (const auto& l : out.dead)
    {
        if (!l.foreground) continue;
        out.crashed.push_back(l);
        if (l.lowMemoryAt && l.beatAt - *l.lowMemoryAt <= crashLowMemoryMs) out.oom.push_back(l);
    }
    std::vector<std::int64_t> ends;
    for (const auto t : earlierEnds)
        if (now - t < crashLoopWindowMs) ends.push_back(t);
    for (const auto& l : out.crashed)
    {
        if (l.beatAt - l.startedAt < crashEarlyMs) ends.push_back(l.beatAt);
        else ends.clear();
    }
    if (ends.size() > 5) ends.erase(ends.begin(), ends.end() - 5);
    out.crashLoop = ends.size() >= 2;
    out.ends = std::move(ends);
    return out;
}

void CrashReports::start()
{
    quietly([this] { judgeEarlierLaunches(); });
    quietly([this] { beat(); });
}

void CrashReports::end()
{
    std::string id;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (ended_) return;
        ended_ = true;
        frames_.clear();
        id = launch_.id;
    }
    store_.remove(launchPrefix() + id);
    store_.remove(loopKey());
}

void CrashReports::beat()
{
    const auto who = owner_();
    const auto session = sessionId_();
    CrashLaunch copy;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (ended_) return;
        launch_.owner = who;
        launch_.sessionId = session;
        launch_.beatAt = nowMs();
        copy = launch_;
    }
    putJson(store_, launchPrefix() + copy.id, copy.toJson());
}

void CrashReports::tick()
{
    bool due = false;
    bool clearLoop = false;
    const auto now = nowMs();
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (ended_) return;
        due = now - launch_.beatAt >= crashBeatMs;
        // Past its first seconds this launch is no early end: earlier early ends no longer make a loop.
        if (!loopCleared_ && now - launch_.startedAt > crashEarlyMs)
        {
            loopCleared_ = true;
            clearLoop = true;
        }
    }
    if (due) quietly([this] { beat(); });
    if (clearLoop) store_.remove(loopKey());
    if (!mediaWanted())
    {
        std::lock_guard<std::mutex> lock(mutex_);
        frames_.clear();
    }
}

void CrashReports::setForeground(bool foreground)
{
    {
        std::lock_guard<std::mutex> lock(mutex_);
        launch_.foreground = foreground;
    }
    quietly([this] { beat(); });
}

void CrashReports::noteMemory(const CrashMemory& memory)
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
            urgent = !launch_.lowMemoryAt || now - *launch_.lowMemoryAt >= crashBeatMs;
            launch_.lowMemoryAt = now;
        }
    }
    // The evidence reaches the device at once: the launch may not live to the next beat.
    if (urgent) quietly([this] { beat(); });
}

void CrashReports::noteEvent(const WireEvent& event)
{
    auto entry = Json::object({{"at", event.createdAt}, {"type", event.type}});
    if (event.data && event.data->dump().size() <= crashBreadcrumbData) entry["data"] = *event.data;
    const auto who = owner_();
    std::lock_guard<std::mutex> lock(mutex_);
    events_.push_back(NotedEvent{who, std::move(entry)});
    if (events_.size() > crashBreadcrumbs) events_.erase(events_.begin());
}

void CrashReports::log(const std::string& message)
{
    const auto line = isoNow() + " " + crashCut(message, crashLogLine);
    const auto who = owner_();
    std::lock_guard<std::mutex> lock(mutex_);
    logLines_.push_back(NotedLine{who, line});
    logBytes_ += line.size() + 1;
    while (logBytes_ > crashLogRingBytes && !logLines_.empty())
    {
        logBytes_ -= logLines_.front().line.size() + 1;
        logLines_.erase(logLines_.begin());
    }
}

bool CrashReports::mediaWanted() const
{
    return allowed_() && statsOn_() && settings_().media;
}

bool CrashReports::frameFresh(std::int64_t takenMs, std::int64_t now)
{
    return takenMs > now - crashReplaySeconds * 1000LL && takenMs <= now;
}

void CrashReports::addFrame(const std::string& image)
{
    if (image.empty() || image.size() > crashMaxReplayFrame || !BugReports::screenshotType(image)) return;
    const auto settings = settings_();
    const bool wanted = mediaWanted();
    const auto who = owner_();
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
    const auto keep = static_cast<std::size_t>(crashReplaySeconds * (std::max)(1, settings.framesPerSecond));
    while (frames_.size() > keep) frames_.pop_front();
}

std::optional<std::string> CrashReports::report(const CrashInput& in)
{
    static const std::set<std::string> kinds{"EXCEPTION", "NATIVE", "HANG", "ASSERT"};
    if (kinds.count(in.kind) == 0) throw std::invalid_argument("kind is one of EXCEPTION, NATIVE, HANG, ASSERT");
    if (!allowed_()) return std::nullopt;
    const auto now = nowMs();
    const auto same = crashSameKey(in);
    {
        std::lock_guard<std::mutex> lock(mutex_);
        for (auto it = seen_.begin(); it != seen_.end();)
        {
            if (it->second <= now) it = seen_.erase(it);
            else ++it;
        }
        if (seen_.count(same) != 0 || madeThisLaunch_ >= crashMaxPerLaunch) return std::nullopt;
        seen_[same] = now + crashSameMs;
    }
    // Everything the report says of the moment is read now, before any wait on the store: a player who signs in
    // meanwhile lends it nothing (their session, level, statistics choice, history or frames).
    // A report made later carries the moment of the crash: its player (the call runs as of that moment), session,
    // statistics choice and level are those of then, never of whoever plays now.
    const auto& then = in.context;
    const auto who = owner_();
    const auto player = subject_();
    const bool statsOn = then ? then->statistics : statsOn_();
    const bool media = statsOn && settings_().media;
    const auto session = then ? then->sessionId : sessionId_();
    const auto level = in.level ? in.level : (then ? then->level : level_());
    const auto reportId = uuidV4();

    CrashBodyInput input;
    input.reportId = reportId;
    input.kind = in.kind;
    input.handled = in.handled;
    input.fatal = in.fatal || in.kind == "NATIVE";
    input.exceptionType = in.type;
    input.message = in.message;
    input.frames = in.frames;
    input.build = opts_.build;
    input.sessionId = session;
    input.occurredAt = then && !then->moment.createdAt.empty() ? then->moment.createdAt : isoFromMs(now);
    input.statsOn = statsOn;
    input.level = level;
    input.position = in.position;
    std::vector<Frame> replay;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        CrashMemory memory;
        memory.usedMb = launch_.usedMb;
        memory.availableMb = launch_.availableMb;
        memory.lowMemory = launch_.lowMemoryAt && now - *launch_.lowMemoryAt <= crashLowMemoryMs;
        input.memory = memory;
        for (const auto& e : events_)
            if (e.owner == who) input.breadcrumbs.push_back(e.entry);
        for (const auto& l : logLines_)
            if (l.owner == who) input.log += (input.log.empty() ? "" : "\n") + l.line;
        // The frames before the crash are this player's own, of its last seconds.
        if (media)
            for (const auto& f : frames_)
                if (f.owner == who && frameFresh(f.takenMs, now)) replay.push_back(f);
    }
    if (static_cast<int>(store_.keys(prefix(who)).size()) >= crashMaxWaiting) return std::nullopt;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        ++madeThisLaunch_;
    }
    auto waiting = Json::object({{"reportId", reportId}, {"madeAt", now}, {"body", crashBody(input, opts_)}});
    if (in.screenshot && media)
    {
        const auto type = BugReports::screenshotType(*in.screenshot);
        if (type && in.screenshot->size() <= crashMaxScreenshot) waiting["screenshot"] = Json::object({{"bytes", base64(*in.screenshot)}, {"type", *type}});
    }
    if (!replay.empty())
    {
        auto frames = Json::array();
        for (const auto& f : replay) frames.push(Json::object({{"at", f.at}, {"image", base64(f.image)}}));
        waiting["replay"] = std::move(frames);
    }
    putJson(store_, prefix(who) + reportId, waiting);
    keepFixedRecord(player);
    return reportId;
}

/// This device keeps a record of the player's fixes once a crash of theirs is known here (a report made, an end seen): its fixes are then told.
void CrashReports::keepFixedRecord(const std::optional<std::string>& player)
{
    if (player && !store_.get(fixedKey(*player))) putJson(store_, fixedKey(*player), Json::object({{"told", Json::array()}}));
}

void CrashReports::judgeEarlierLaunches()
{
    const auto lock = NamedLocks::take(launchPrefix() + "lock");
    std::string ownId;
    {
        std::lock_guard<std::mutex> guard(mutex_);
        ownId = launch_.id;
    }
    std::vector<CrashLaunch> launches;
    for (const auto& key : store_.keys(launchPrefix()))
    {
        const auto json = getJson(store_, key);
        if (!json) continue;
        auto l = CrashLaunch::fromJson(*json);
        if (l && l->id != ownId) launches.push_back(std::move(*l));
    }
    std::vector<std::int64_t> earlier;
    if (const auto kept = getJson(store_, loopKey()))
        for (const auto& t : (*kept)["ends"].items())
            if (t.isInteger()) earlier.push_back(t.asInt());
    const auto judged = judge(launches, nowMs(), earlier);
    std::optional<std::string> reportId;
    for (const auto& l : judged.oom)
    {
        if (!allowed_()) break;
        const auto id = uuidV4();
        CrashBodyInput input;
        input.reportId = id;
        input.kind = "OOM";
        input.handled = false;
        input.fatal = true;
        input.exceptionType = "OutOfMemory";
        input.message = "The app ended with its memory low";
        input.build = l.build;
        input.sessionId = l.sessionId;
        input.occurredAt = isoFromMs(l.beatAt);
        CrashMemory memory;
        memory.usedMb = l.usedMb;
        memory.availableMb = l.availableMb;
        memory.lowMemory = true;
        input.memory = memory;
        input.statsOn = false;
        putJson(store_, prefix(l.owner) + id, Json::object({{"reportId", id}, {"madeAt", nowMs()}, {"body", crashBody(input, opts_)}}));
        reportId = id;
    }
    // A player whose launch ended in front of them hears of its fix too (an out-of-memory report, the engine's crash reporter, a dump).
    for (const auto& l : judged.crashed) keepFixedRecord(l.owner == anonOwner ? std::nullopt : std::optional<std::string>(l.owner));
    for (const auto& l : judged.dead) store_.remove(launchPrefix() + l.id);
    if (!judged.ends.empty())
    {
        auto ends = Json::array();
        for (const auto t : judged.ends) ends.push(t);
        putJson(store_, loopKey(), Json::object({{"ends", ends}}));
    }
    else
    {
        store_.remove(loopKey());
    }
    if (!judged.crashed.empty())
    {
        const auto& last = judged.crashed.back();
        CrashedLastTime told;
        told.at = isoFromMs(last.beatAt);
        told.build = last.build;
        if (std::any_of(judged.oom.begin(), judged.oom.end(), [&last](const CrashLaunch& l) { return l.id == last.id; })) told.reportId = reportId;
        told.crashLoop = judged.crashLoop;
        if (last.owner != anonOwner) told.subject = last.owner;
        told.sessionId = last.sessionId;
        std::lock_guard<std::mutex> guard(mutex_);
        lastTime_ = std::move(told);
    }
}

std::optional<CrashedLastTime> CrashReports::crashedLastTime() const
{
    std::lock_guard<std::mutex> lock(mutex_);
    return lastTime_;
}

int CrashReports::waiting()
{
    return static_cast<int>(store_.keys(prefix(owner_())).size());
}

void CrashReports::move(const std::string& from, const std::string& to)
{
    if (from == to) return;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        for (auto& e : events_)
            if (e.owner == from) e.owner = to;
        for (auto& l : logLines_)
            if (l.owner == from) l.owner = to;
        for (auto& f : frames_)
            if (f.owner == from) f.owner = to;
    }
    for (const auto& key : store_.keys(prefix(from)))
    {
        const auto w = getJson(store_, key);
        if (w && w->getString("reportId")) putJson(store_, prefix(to) + *w->getString("reportId"), *w);
        store_.remove(key);
    }
}

void CrashReports::drop(const std::string& owner)
{
    for (const auto& key : store_.keys(prefix(owner))) store_.remove(key);
    store_.remove(fixedKey(owner));
    std::lock_guard<std::mutex> lock(mutex_);
    events_.erase(std::remove_if(events_.begin(), events_.end(), [&owner](const NotedEvent& e) { return e.owner == owner; }), events_.end());
    logLines_.erase(std::remove_if(logLines_.begin(), logLines_.end(), [&owner](const NotedLine& l) { return l.owner == owner; }), logLines_.end());
    frames_.erase(std::remove_if(frames_.begin(), frames_.end(), [&owner](const Frame& f) { return f.owner == owner; }), frames_.end());
    logBytes_ = 0;
    for (const auto& l : logLines_) logBytes_ += l.line.size() + 1;
}

void CrashReports::resetBackoff()
{
    std::lock_guard<std::mutex> lock(mutex_);
    waitUntil_.clear();
}

bool CrashReports::afterFailure(const Error& e, const std::string& key, const Json& w, std::int64_t now, CrashFlushResult& result)
{
    const auto reportId = *w.getString("reportId");
    if (!w.getString("crashId") && crashReportRefused(e))
    {
        store_.remove(key);
        result.dropped.push_back(CrashDropped{reportId, e.code(), "report"});
        return true;
    }
    if (e.code() != "context_changed")
    {
        std::lock_guard<std::mutex> lock(mutex_);
        waitUntil_[reportId] = now + crashWaitMs(e);
    }
    result.stoppedBy = e.code();
    return false;
}

void CrashReports::sendFile(const Json& w, const std::string& part, const std::string& owner, CrashFlushResult& result)
{
    PlayerCall put;
    put.method = "PUT";
    put.owner = owner;
    if (part == "screenshot")
    {
        put.body = fromBase64(w["screenshot"].getString("bytes").value_or(""));
        put.headers.set("content-type", w["screenshot"].getString("type").value_or("image/jpeg"));
    }
    else
    {
        auto frames = Json::array();
        for (const auto& f : w["replay"].items()) frames.push(Json::object({{"at", f.getString("at").value_or("")}, {"image", f.getString("image").value_or("")}}));
        put.json = Json::object({{"frames", frames}});
    }
    try
    {
        api_.player("/v1/me/crashes/" + urlEncode(*w.getString("crashId")) + "/" + part, put);
    }
    catch (const Error& e)
    {
        // The report is in: a picture it already has is done, one refused for good is let go.
        if (!crashFileRefused(e)) throw;
        if (e.code() != part + "_exists") result.dropped.push_back(CrashDropped{*w.getString("reportId"), e.code(), part});
    }
}

CrashFlushResult CrashReports::flush()
{
    CrashFlushResult result;
    const auto player = subject_();
    if (!player) return result;
    const auto now = nowMs();
    {
        std::lock_guard<std::mutex> lock(mutex_);
        for (auto it = waitUntil_.begin(); it != waitUntil_.end();)
        {
            if (it->second <= now) it = waitUntil_.erase(it);
            else ++it;
        }
    }
    std::vector<std::pair<std::string, Json>> queue;
    for (const auto& key : store_.keys(prefix(*player)))
    {
        auto w = getJson(store_, key);
        if (w && w->isObject() && w->getString("reportId")) queue.emplace_back(key, std::move(*w));
    }
    std::stable_sort(queue.begin(), queue.end(), [](const auto& a, const auto& b) { return a.second.getInt("madeAt").value_or(0) < b.second.getInt("madeAt").value_or(0); });
    for (auto& [key, w] : queue)
    {
        const auto reportId = *w.getString("reportId");
        {
            std::lock_guard<std::mutex> lock(mutex_);
            const auto until = waitUntil_.find(reportId);
            if (until != waitUntil_.end() && until->second > now) continue;
        }
        try
        {
            if (!w.getString("crashId"))
            {
                PlayerCall post;
                post.method = "POST";
                post.json = w["body"];
                post.owner = *player;
                const auto answer = api_.player("/v1/me/crashes", post);
                const auto& report = answer.body()["report"];
                const auto id = report.getString("id");
                if (!id) throw Error("invalid_answer", "The server answered without the report.");
                w["crashId"] = *id;
                w["wants"] = Json::object({{"screenshot", report["wants"].getBool("screenshot").value_or(false)}, {"replay", report["wants"].getBool("replay").value_or(false)}});
                if ((w.contains("screenshot") && w["wants"].getBool("screenshot").value_or(false)) || (w.contains("replay") && w["wants"].getBool("replay").value_or(false)))
                    putJson(store_, key, w);
            }
            const bool wantsShot = w["wants"].getBool("screenshot").value_or(false);
            const bool wantsReplay = w["wants"].getBool("replay").value_or(false);
            if (w.contains("screenshot") && wantsShot)
            {
                sendFile(w, "screenshot", *player, result);
                w.erase("screenshot");
                if (w.contains("replay") && wantsReplay) putJson(store_, key, w);
            }
            if (w.contains("replay") && wantsReplay) sendFile(w, "replay", *player, result);
            store_.remove(key);
            {
                std::lock_guard<std::mutex> lock(mutex_);
                waitUntil_.erase(reportId);
            }
            result.sent += 1;
        }
        catch (const Error& e)
        {
            if (!afterFailure(e, key, w, now, result)) return result;
        }
        catch (const std::exception& other)
        {
            // Not the SDK's own failure: read as no answer, the report stays.
            if (!afterFailure(Error("network_error", other.what()), key, w, now, result)) return result;
        }
    }
    return result;
}

std::vector<CrashIssueView> CrashReports::mine()
{
    const auto player = subject_();
    const auto answer = api_.player("/v1/me/crashes", PlayerCall());
    std::vector<CrashIssueView> issues;
    for (const auto& item : answer.body()["issues"].items())
        if (item.isObject()) issues.push_back(CrashIssueView::fromJson(item));
    if (player) tellFixed(*player, issues);
    if (subject_() != player) throw Error("context_changed", "The player changed while the crashes were read; they were dropped.");
    return issues;
}

void CrashReports::checkFixed()
{
    const auto player = subject_();
    if (player && store_.get(fixedKey(*player))) mine();
}

void CrashReports::tellFixed(const std::string& who, const std::vector<CrashIssueView>& issues)
{
    std::lock_guard<std::recursive_mutex> lock(tellMutex_);
    if (telling_) return;
    telling_ = true;
    struct Done
    {
        bool& flag;
        ~Done() { flag = false; }
    } done{telling_};
    tellFixedLocked(who, issues);
}

void CrashReports::tellFixedLocked(const std::string& who, const std::vector<CrashIssueView>& issues)
{
    std::optional<std::vector<std::string>> told;
    if (const auto kept = getJson(store_, fixedKey(who)); kept && kept->isObject())
    {
        told.emplace();
        for (const auto& id : (*kept)["told"].items())
            if (id.isString()) told->push_back(id.asString());
    }
    // Another player came in while the record was read: the fixes are theirs to hear when they are back.
    if (subject_() != std::optional<std::string>(who)) return;
    const auto result = newlyFixed(issues, told);
    std::set<std::string> untold;
    for (const auto& issue : result.fixed)
    {
        // A fix counts as told only when the game listens; otherwise it waits for the next look.
        bool heard = false;
        quietly([this, &who, &issue, &heard] { heard = fixedTold_ && fixedTold_(who, issue); });
        if (!heard) untold.insert(issue.id);
    }
    auto ids = Json::array();
    for (const auto& id : result.told)
        if (untold.count(id) == 0) ids.push(id);
    putJson(store_, fixedKey(who), Json::object({{"told", ids}}));
}
}  // namespace krtu::detail
