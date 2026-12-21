#pragma once

#include <cstdint>
#include <map>
#include <mutex>
#include <optional>
#include <string>

#include "CrashesCapture.h"
#include "CrashesContext.h"
#include "CrashesFixed.h"
#include "CrashesLaunches.h"
#include "CrashesQueue.h"

namespace krtu::detail
{
/// Makes a crash report and keeps it on the device: its body is frozen here (so sending it again after a lost answer gets the same report),
/// with the moment of the crash read before anything waits. `mutex_` guards the same-crash window and the count of this launch's reports
/// and is a leaf.
class CrashesMaker
{
public:
    CrashesMaker(const Resolved& opts, const CrashesContext& context, CrashesQueue& queue, CrashesCapture& capture, CrashesLaunches& launches, CrashesFixed& fixed)
        : opts_(opts), context_(context), queue_(queue), capture_(capture), launches_(launches), fixed_(fixed)
    {
    }

    /// The picture and the frames are wanted: the module on, the player's statistics on, the studio's media on.
    bool mediaWanted() const;
    /// Keeps a report on this device; its id, or nothing when the module is off, the same crash came less than a minute ago, or too many wait.
    /// std::invalid_argument for a kind that is not one the game reports.
    std::optional<std::string> report(const CrashInput& input);

private:
    /// Whether this crash is a new one (not the same one a minute ago, not past the launch's limit); it is counted as seen.
    bool admit(const CrashInput& input, std::int64_t now);
    CrashBodyInput bodyInput(const CrashInput& in, const std::string& reportId, std::int64_t now, const CrashesCapture::Snapshot& history, bool statsOn);
    /// The record the device keeps for the report: the body, and the picture and the frames only while their statistics are on.
    Json record(const CrashInput& in, const CrashBodyInput& input, bool media, const CrashesCapture::Snapshot& history, std::int64_t now);

    const Resolved& opts_;
    const CrashesContext& context_;
    CrashesQueue& queue_;
    CrashesCapture& capture_;
    CrashesLaunches& launches_;
    CrashesFixed& fixed_;
    std::mutex mutex_;
    std::map<std::string, std::int64_t> seen_;
    int madeThisLaunch_ = 0;
};
}  // namespace krtu::detail
