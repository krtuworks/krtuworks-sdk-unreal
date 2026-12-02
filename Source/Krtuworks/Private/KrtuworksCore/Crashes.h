#pragma once

#include <cstdint>
#include <deque>
#include <functional>
#include <map>
#include <mutex>
#include <optional>
#include <string>
#include <vector>

#include "Api.h"
#include "Events.h"

namespace krtu::detail
{
/// One launch's marker, kept on the device and written again every few seconds while the launch lives.
struct CrashLaunch
{
    std::string id;
    std::string owner;
    std::string build;
    std::optional<std::string> sessionId;
    std::int64_t startedAt = 0;
    std::int64_t beatAt = 0;
    /// In front of the player at the last beat (an app in the background may be closed by the system).
    bool foreground = true;
    /// When the game last told the SDK the device ran low on memory: a launch that ends within a minute of it ended out of memory.
    std::optional<std::int64_t> lowMemoryAt;
    std::optional<int> usedMb;
    std::optional<int> availableMb;

    Json toJson() const;
    static std::optional<CrashLaunch> fromJson(const Json& json);
};

/// How earlier launches ended.
struct CrashJudgement
{
    std::vector<CrashLaunch> dead;
    /// Over, in front of the player, without closing.
    std::vector<CrashLaunch> crashed;
    /// Crashed with a low-memory warning in the minute before their last beat: the only ends the SDK reports itself.
    std::vector<CrashLaunch> oom;
    std::vector<std::int64_t> ends;
    bool crashLoop = false;
};

/// Everything a crash report's body is made of.
struct CrashBodyInput
{
    std::string reportId;
    std::string kind;
    bool handled = false;
    bool fatal = false;
    std::string exceptionType;
    std::string message;
    std::vector<CrashFrame> frames;
    std::string build;
    std::optional<std::string> sessionId;
    std::string occurredAt;
    std::optional<CrashMemory> memory;
    bool statsOn = false;
    std::optional<std::string> level;
    std::optional<EventPosition> position;
    std::vector<Json> breadcrumbs;
    std::string log;
};

/// Crash reports, the rules of krtuworks-sdk-js/src/crashes.ts: a report is kept on the device first and sent when
/// it can be, its picture and the frames before it right after it when the server asks. The body is frozen when
/// the report is made, so sending it again after a lost answer gets the same report. The server always takes the
/// crash itself; what the player did and where, the picture and the frames only while their statistics are on.
/// Fatal crashes go through the engine's crash reporter, not through here; the core never walks a stack.
class CrashReports
{
public:
    CrashReports(const Resolved& opts, KeyValueStore& store, Api& api, std::function<std::string()> owner, std::function<std::optional<std::string>()> subject,
                 std::function<std::optional<std::string>()> sessionId, std::function<bool()> allowed, std::function<bool()> statsOn,
                 std::function<CrashSettings()> settings, std::function<std::optional<std::string>()> level,
                 std::function<bool(const std::string& who, const CrashIssueView&)> fixedTold);

    /// The body the server takes for a crash: the crash itself always, what the player did and where only with `statsOn`.
    static Json crashBody(const CrashBodyInput& input, const Resolved& opts);
    struct Fixed
    {
        std::vector<CrashIssueView> fixed;
        std::vector<std::string> told;
    };
    /// The issues fixed since the last look; the first look of a player on this device (`told` unknown) tells nothing.
    static Fixed newlyFixed(const std::vector<CrashIssueView>& issues, const std::optional<std::vector<std::string>>& told);
    /// Launches of earlier runs that are over (not seen for 30 s): which ended in front of the player without
    /// closing, which of those had the low-memory evidence, and whether the last two such ends came within their
    /// first 30 s and within 10 minutes of each other (a crash loop).
    static CrashJudgement judge(const std::vector<CrashLaunch>& launches, std::int64_t now, const std::vector<std::int64_t>& earlierEnds);
    /// A frame taken at `takenMs` is of the last 15 seconds before `now`: after minutes in the background the ring holds no frames of the crash.
    static bool frameFresh(std::int64_t takenMs, std::int64_t now);

    /// Reads how earlier launches ended and writes this launch's marker.
    void start();
    /// The launch closed cleanly: its marker and the loop record go, nothing is told next time.
    void end();
    /// One beat of the background work: the marker every 5 s, the crash loop record once this launch is past its first 30 s.
    void tick();
    void setForeground(bool foreground);
    void noteMemory(const CrashMemory& memory);
    void noteEvent(const WireEvent& event);
    void log(const std::string& message);
    /// A frame of the screen (a JPEG) into the ring of the last 15 seconds; ignored while the frames are not wanted.
    /// The frame belongs to the player of the call; a report carries only its own player's frames.
    void addFrame(const std::string& image);
    /// The picture and the frames are wanted: the module on, the player's statistics on, the studio's media on.
    bool mediaWanted() const;
    /// Keeps a report on this device; its id, or nothing when the module is off, the same crash came less than a
    /// minute ago, or too many wait. std::invalid_argument for a kind that is not one the game reports.
    std::optional<std::string> report(const CrashInput& input);
    std::optional<CrashedLastTime> crashedLastTime() const;
    int waiting();
    void move(const std::string& from, const std::string& to);
    void drop(const std::string& owner);
    CrashFlushResult flush();
    void resetBackoff();
    /// The player's crash issues in this app, newest first; fixes not told yet are told.
    std::vector<CrashIssueView> mine();
    /// At a player's arrival: only when this device keeps a record for them (they crashed here, or the app read their crashes).
    void checkFixed();

private:
    std::string prefix(const std::string& who) const;
    std::string launchPrefix() const;
    std::string loopKey() const;
    std::string fixedKey(const std::string& who) const;
    void beat();
    void judgeEarlierLaunches();
    void keepFixedRecord(const std::optional<std::string>& player);
    /// A refusal that drops the report (true: go on with the next) or a failure that keeps it with a wait (false: the flush stops).
    bool afterFailure(const Error& e, const std::string& key, const Json& w, std::int64_t now, CrashFlushResult& result);
    void sendFile(const Json& w, const std::string& part, const std::string& owner, CrashFlushResult& result);
    void tellFixed(const std::string& who, const std::vector<CrashIssueView>& issues);
    void tellFixedLocked(const std::string& who, const std::vector<CrashIssueView>& issues);

    const Resolved& opts_;
    KeyValueStore& store_;
    Api& api_;
    std::function<std::string()> owner_;
    std::function<std::optional<std::string>()> subject_;
    std::function<std::optional<std::string>()> sessionId_;
    std::function<bool()> allowed_;
    std::function<bool()> statsOn_;
    std::function<CrashSettings()> settings_;
    std::function<std::optional<std::string>()> level_;
    /// Tells the game a fix; false when no one listens (the fix then waits for the next look).
    std::function<bool(const std::string& who, const CrashIssueView&)> fixedTold_;

    mutable std::mutex mutex_;
    std::recursive_mutex tellMutex_;
    bool telling_ = false;
    CrashLaunch launch_;
    bool ended_ = false;
    bool loopCleared_ = false;
    std::optional<CrashedLastTime> lastTime_;
    std::map<std::string, std::int64_t> seen_;
    int madeThisLaunch_ = 0;
    std::map<std::string, std::int64_t> waitUntil_;
    /// The history is kept with the owner it was made under; a report takes only its own owner's.
    struct NotedEvent
    {
        std::string owner;
        Json entry;
    };
    struct NotedLine
    {
        std::string owner;
        std::string line;
    };
    std::vector<NotedEvent> events_;
    std::vector<NotedLine> logLines_;
    std::size_t logBytes_ = 0;
    struct Frame
    {
        std::string owner;
        std::int64_t takenMs = 0;
        std::string at;
        std::string image;
    };
    std::deque<Frame> frames_;
};
}  // namespace krtu::detail
