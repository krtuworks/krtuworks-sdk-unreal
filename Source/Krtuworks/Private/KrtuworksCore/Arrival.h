#pragma once

#include <atomic>
#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "Announcements.h"
#include "Bugs.h"
#include "ClientConfig.h"
#include "ClientHandlers.h"
#include "Crashes.h"
#include "Economy.h"
#include "Entitlements.h"
#include "Files.h"
#include "Flusher.h"
#include "MobileStore.h"
#include "OwnerData.h"
#include "PlatformMirror.h"
#include "Presence.h"
#include "RemoteConfig.h"
#include "SignIns.h"
#include "StatsConsent.h"

namespace krtu::detail
{
/// What follows a player's arrival: the anonymous queues go to the first player; a merged account's waiting queues move
/// here once the server confirms the merge; the session opens; unfinished saves are finished; the queues are sent.
/// Without a player, the game identity's account is tried once per launch, then a guest the server could not make on
/// an earlier launch is tried again. Runs on the client's settler worker.
class Arrival
{
public:
    struct Parts
    {
        const Resolved& options;
        Identity& identity;
        Api& api;
        RemoteConfig& config;
        ClientConfig& clientConfig;
        SessionKeeper& sessions;
        BugReports& bugs;
        CrashReports& crashes;
        Files& files;
        Announcements& announcements;
        StatsConsent& consent;
        Entitlements& licences;
        Presence& presence;
        Economy& economy;
        MobileStore& mobileStore;
        PlatformMirror& mirror;
        Flusher& flusher;
        ClientHandlers& handlers;
        SignIns& signIns;
        Worker& economyWorker;
        /// Every part that keeps data for a player.
        const std::vector<OwnerData*>& owners;
        /// The platform's services of a game (null otherwise).
        PlatformServices* platform;
        std::function<bool()> stopping;
    };

    explicit Arrival(const Parts& parts);

    /// What follows a player's arrival, or, with nobody signed in, the start of a launch with no player. `startedAt`: the identity's generation when the launch's own
    /// settle was posted; if the player changed since, the sign-in's own settle is behind this one in the queue and this one does nothing, so one arrival is not done twice.
    void settle(std::optional<int> startedAt = std::nullopt);

private:
    void settleMerges(const std::string& current);
    /// The game identity's account, once per launch and only when the player did not sign out on purpose. True when it signed a player in.
    bool signInWithPlatformOnce();

    Parts p_;
    std::atomic<bool> platformTried_{false};
};
}  // namespace krtu::detail
