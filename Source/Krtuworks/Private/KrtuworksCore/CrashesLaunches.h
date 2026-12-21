#pragma once

#include <cstdint>
#include <mutex>
#include <set>
#include <optional>
#include <string>
#include <vector>

#include "CrashesContext.h"
#include "CrashesFixed.h"
#include "CrashesModel.h"
#include "CrashesQueue.h"

namespace krtu::detail
{
/// This launch's marker (written again every few seconds while it lives) and the judgement of how earlier launches ended. `mutex_` guards
/// the marker and what was judged and is a leaf; the named lock `launch:lock` makes one judgement of the markers at a time across
/// clients on one store.
class CrashesLaunches
{
public:
    CrashesLaunches(const Resolved& opts, KeyValueStore& store, const CrashesContext& context, CrashesQueue& queue, CrashesFixed& fixed);

    /// Launches of earlier runs that are over (not seen for 30 s): which ended in front of the player without closing, which of those had the
    /// low-memory evidence, and whether the last two such ends came within their first 30 s and within 10 minutes of each other (a crash loop).
    static CrashJudgement judge(const std::vector<CrashLaunch>& launches, std::int64_t now, const std::vector<std::int64_t>& earlierEnds);

    /// Reads how earlier launches ended and writes this launch's marker.
    void start();
    /// The launch closed cleanly: its marker and the loop record go, nothing is told next time. False when it was closed already.
    bool end();
    /// One beat of the background work: the marker every 5 s, the crash loop record once this launch is past its first 30 s. False when the launch ended.
    bool tick();
    void setForeground(bool foreground);
    void noteMemory(const CrashMemory& memory);
    /// What the game last said of the device's memory, at `now`.
    CrashMemory memoryNow(std::int64_t now);
    std::optional<CrashedLastTime> crashedLastTime() const;

private:
    std::string prefix() const;
    std::string loopKey() const;
    void beat();
    /// Earlier launches that are over: a crash told, an out-of-memory end reported, a crash loop noticed. `late`: the launches seen alive at the start, judged again once their time was up.
    void judgeEarlier(bool late = false);
    /// Keeps the report of a launch that ended out of memory, under the owner it ran for.
    std::string reportOom(const CrashLaunch& launch, bool late);
    void rememberEnds(const CrashJudgement& judged);
    void tellLastTime(const CrashJudgement& judged, const std::optional<std::string>& oomReportId, bool late);

    const Resolved& opts_;
    KeyValueStore& store_;
    const CrashesContext& context_;
    CrashesQueue& queue_;
    CrashesFixed& fixed_;
    mutable std::mutex mutex_;
    CrashLaunch launch_;
    bool ended_ = false;
    bool loopCleared_ = false;
    /// The launches seen alive at the start, and when the last of them has had its time (0: nothing to look at again).
    std::set<std::string> watching_;
    std::int64_t recheckAt_ = 0;
    std::optional<CrashedLastTime> lastTime_;
};
}  // namespace krtu::detail
