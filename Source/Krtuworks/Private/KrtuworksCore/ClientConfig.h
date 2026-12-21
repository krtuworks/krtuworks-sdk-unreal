#pragma once

#include <atomic>
#include <functional>
#include <map>
#include <string>

#include "Identity.h"
#include "RemoteConfig.h"
#include "Sessions.h"

namespace krtu::detail
{
/// The app's remote config as the client uses it: asking the server (and what a failed first launch means), what the
/// gate says (an update, maintenance, the build switched off), and the sessions switch that follows the config.
/// `firstLaunchOffline_` is atomic; nothing else is held and no lock is taken here.
class ClientConfig
{
public:
    /// `configRead` is told whether the announcements module is on after each read; `stopping` is true once the client is winding down.
    ClientConfig(const Resolved& opts, RemoteConfig& config, Identity& identity, SessionKeeper& sessions, std::function<void(bool)> configRead, std::function<bool()> stopping);

    /// Asks the server for the config; a failed first launch of a game that needs the server is remembered (the
    /// gate says so) until the server answers.
    bool refresh();
    /// A game that needs the server on its very first launch asks it now, when it has no copy yet.
    void askOnFirstLaunch();
    /// A gate screen comes before any announcement: an update, maintenance, the build switched off, a first launch offline.
    bool gateClosed() const;
    Gate gate() const;
    std::map<std::string, bool> moduleStates() const;
    /// Whether a session is wanted now: sessions on, the module on, the build not switched off altogether.
    bool sessionsWanted() const;
    /// The sessions switch as the config has it now, with no new build: on opens the player's session, off ends it.
    void applySessionsSwitch();
    /// The crashReports module is on and the owner did not switch this build off.
    bool crashesAllowed() const;

private:
    const Resolved& opts_;
    RemoteConfig& config_;
    Identity& identity_;
    SessionKeeper& sessions_;
    std::function<void(bool)> configRead_;
    std::function<bool()> stopping_;
    std::atomic<bool> firstLaunchOffline_{false};
};
}  // namespace krtu::detail
