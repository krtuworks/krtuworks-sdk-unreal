#pragma once

#include <functional>
#include <optional>
#include <string>

#include "Bugs.h"
#include "Crashes.h"
#include "Events.h"
#include "Positions.h"
#include "Presence.h"
#include "Progression.h"
#include "RemoteConfig.h"
#include "Sessions.h"
#include "StatsConsent.h"

namespace krtu::detail
{
/// What the app tells the SDK about play: events (when the player, the owner's switches and the module allow), errors,
/// the levels the player is in and the deaths and positions inside them. Nothing is held here and no lock is taken (the
/// queues it feeds keep their own).
class Telemetry
{
public:
    Telemetry(const Resolved& opts, EventQueue& events, BugReports& bugs, CrashReports& crashes, SessionKeeper& sessions, RemoteConfig& config, ProgressionTracker& levels, PositionSampler& positions,
              Presence& presence, StatsConsent& consent);

    /// Keeps the event when allowed; false when the player, the owner or the module said no.
    bool track(const std::string& type, const Json& data, const std::optional<EventPosition>& position, const std::optional<int>& schemaVersion);
    bool error(const std::string& message, const std::string& kind, const std::optional<std::string>& fingerprint, bool handled);
    /// A line for the reports' logs.
    void log(const std::string& message);
    /// The player's statistics are on and the owner did not switch this build's statistics off.
    bool statisticsOn() const;
    /// The level in play as `world/level/part`.
    std::optional<std::string> levelLabel() const;

    void levelStart(const LevelRef& level);
    void levelFinish(const std::string& outcome, const std::optional<double>& score);
    void levelCheckpoint(const std::string& name);
    void levelRestart();
    bool death(const std::string& cause, const std::optional<std::string>& enemy, const std::optional<EventPosition>& position);
    bool samplePosition(const EventPosition& position);

private:
    bool allowed(const std::string& module) const;

    const Resolved& opts_;
    EventQueue& events_;
    BugReports& bugs_;
    CrashReports& crashes_;
    SessionKeeper& sessions_;
    RemoteConfig& config_;
    ProgressionTracker& levels_;
    PositionSampler& positions_;
    Presence& presence_;
    StatsConsent& consent_;
};
}  // namespace krtu::detail
