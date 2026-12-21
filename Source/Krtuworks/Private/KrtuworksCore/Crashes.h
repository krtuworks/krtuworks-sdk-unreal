#pragma once

#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "Api.h"
#include "OwnerData.h"
#include "CrashesBody.h"
#include "CrashesCapture.h"
#include "CrashesContext.h"
#include "CrashesFixed.h"
#include "CrashesLaunches.h"
#include "CrashesMaker.h"
#include "CrashesModel.h"
#include "CrashesQueue.h"
#include "CrashesSender.h"
#include "Events.h"

namespace krtu::detail
{
/// Crash reports, the rules of krtuworks-sdk-js/src/crashes.ts: a report is kept on the device first and sent when
/// it can be, its picture and the frames before it right after it when the server asks. The body is frozen when
/// the report is made, so sending it again after a lost answer gets the same report. The server always takes the
/// crash itself; what the player did and where, the picture and the frames only while their statistics are on.
/// Fatal crashes go through the engine's crash reporter, not through here; the core never walks a stack.
///
/// This class builds the parts, wires them and passes the calls on; each part owns its state and its mutex, and every one of them is a
/// leaf (nothing is called while it is held): CrashesLaunches the marker and the judgement, CrashesCapture the history, CrashesMaker the
/// same-crash window, CrashesSender the waits, CrashesFixed the telling (a recursive one, held while the game's callback runs). The only
/// named lock is the launch markers' (`launch:lock`), held while earlier launches are judged and nothing else is locked inside it.
class CrashReports : public OwnerData
{
public:
    void adoptAnonymous(const std::string& player) override { move(anonOwner, player); }
    void merged(const std::string& previous, const std::string& current) override { move(previous, current); }
    void deleted(const std::string& owner) override { drop(owner); }

    CrashReports(const Resolved& opts, KeyValueStore& store, Api& api, std::function<std::string()> owner, std::function<std::optional<std::string>()> subject,
                 std::function<std::optional<std::string>()> sessionId, std::function<bool()> allowed, std::function<bool()> statsOn,
                 std::function<CrashSettings()> settings, std::function<std::optional<std::string>()> level,
                 std::function<bool(const std::string& who, const CrashIssueView&)> fixedTold, std::function<void(const CrashedLastTime&)> lateTold);

    /// The body the server takes for a crash: the crash itself always, what the player did and where only with `statsOn`.
    static Json crashBody(const CrashBodyInput& input, const Resolved& opts) { return crashbody::make(input, opts); }
    using Fixed = CrashesFixed::Told;
    static Fixed newlyFixed(const std::vector<CrashIssueView>& issues, const std::optional<std::vector<std::string>>& told) { return CrashesFixed::newlyFixed(issues, told); }
    static CrashJudgement judge(const std::vector<CrashLaunch>& launches, std::int64_t now, const std::vector<std::int64_t>& earlierEnds)
    {
        return CrashesLaunches::judge(launches, now, earlierEnds);
    }
    static bool frameFresh(std::int64_t takenMs, std::int64_t now) { return CrashesCapture::frameFresh(takenMs, now); }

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
    void addFrame(const std::string& image);
    /// The picture and the frames are wanted: the module on, the player's statistics on, the studio's media on.
    bool mediaWanted() const;
    /// Keeps a report on this device; its id, or nothing when the module is off, the same crash came less than a minute ago, or too many wait.
    /// std::invalid_argument for a kind that is not one the game reports.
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
    CrashesContext context_;
    CrashesQueue queue_;
    CrashesCapture capture_;
    CrashesFixed fixed_;
    CrashesLaunches launches_;
    CrashesMaker maker_;
    CrashesSender sender_;
};
}  // namespace krtu::detail
