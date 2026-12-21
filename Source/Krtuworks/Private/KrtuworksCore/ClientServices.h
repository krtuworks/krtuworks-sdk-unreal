#pragma once

#include <memory>

#include "Announcements.h"
#include "Api.h"
#include "Arrival.h"
#include "BackgroundLoop.h"
#include "BugApi.h"
#include "Bugs.h"
#include "ClientConfig.h"
#include "ClientContext.h"
#include "ClientHandlers.h"
#include "ClientTick.h"
#include "CrashApi.h"
#include "Crashes.h"
#include "Economy.h"
#include "Entitlements.h"
#include "Events.h"
#include "Experiments.h"
#include "FileSaves.h"
#include "Files.h"
#include "Flusher.h"
#include "GuestAccount.h"
#include "Identity.h"
#include "LeaderboardReads.h"
#include "LinkReminders.h"
#include "MobileAds.h"
#include "MobileStore.h"
#include "PlatformAccount.h"
#include "PlatformLinks.h"
#include "PlatformMirror.h"
#include "ErasedOwners.h"
#include "OwnerErasure.h"
#include "SharedOwnerRecords.h"
#include "PlayerLifecycle.h"
#include "Positions.h"
#include "Presence.h"
#include "ProfileApi.h"
#include "Progress.h"
#include "ProgressApi.h"
#include "Progression.h"
#include "Purchases.h"
#include "RemoteConfig.h"
#include "Sessions.h"
#include "SignIns.h"
#include "StatsConsent.h"
#include "StudioServerCalls.h"
#include "StudioServerDeviceKey.h"
#include "StudioServerLicence.h"
#include "StudioServerTokens.h"
#include "Telemetry.h"

namespace krtu::detail
{
/// Every part the client is made of, built and joined here: each part keeps its own state (and its own mutex where it
/// has one) and is given only what it needs, as a reference or a call, in its constructor. The client's own calls only
/// forward to these. The order of the members is the order they are built in (each from the ones above it) and the
/// reverse of the order they end in: the workers and the loop, which call into the parts, come last.
class ClientServices
{
public:
    explicit ClientServices(Options o);

    /// Loads what is kept, joins the parts that talk to each other, and starts the first settling and the loop.
    void start();
    /// Stops the loop and the workers after what waits in memory reached the store. The first call does it, later ones do nothing.
    void shutdown();
    /// Waits for the work that follows a player's arrival, the work it starts included (see `ready` in the .cpp).
    void ready();

    // The core: who plays, what is sent where, the app's settings.
    /// The fence of an erasure: what is written for an erased owner is dropped. Declared before `store`, which is its guard.
    ErasedOwners erased;
    Resolved options;
    std::shared_ptr<KeyValueStore> store;
    std::shared_ptr<KeyValueStore> secrets;
    std::shared_ptr<HttpTransport> http;
    std::shared_ptr<PlatformServices> platform;
    /// The platform's services of a game (null otherwise).
    PlatformServices* gamePlatform;
    Clock clock;
    /// Ends the wait for the game identity's first answer when the client shuts down.
    CancelToken identityStop;
    Identity identity;
    ClientContext context;
    ClientHandlers handlers;
    Api api;

    // The queues kept per player, the session, the files.
    EventQueue events;
    ProgressQueue progress;
    SessionKeeper sessions;
    RemoteConfig config;
    Files files;
    ProgressionTracker levels;
    BugReports bugs;
    CrashReports crashes;

    // The player's records of the platform and the economy.
    Presence presence;
    PositionSampler positions;
    Entitlements licences;
    CancelToken economyStop;
    Economy economy;
    MobileStore mobileStore;
    MobileAds mobileAds;
    /// The launch's settling of unfinished purchases waits minutes between searches: a worker of its own.
    Worker economyWorker;
    /// Runs what follows an arrival and a save; stopped by `shutdown` before anything is taken apart.
    Worker settler;
    Announcements announcements;

    // What the app calls.
    StatsConsent consent;
    ClientConfig clientConfig;
    Experiments experiments;
    Telemetry telemetry;
    LinkReminders reminders;
    Flusher flusher;
    PlatformAccount account;
    ProgressApi progressApi;
    LeaderboardReads leaderboards;
    PlatformMirror mirror;
    PlatformLinks platformLinks;
    FileSaves fileSaves;
    BugApi bugApi;
    CrashApi crashApi;
    GuestAccount guest;
    ProfileApi profile;
    Purchases purchases;
    SignIns signIns;

    // The player's calls to the studio's own server.
    StudioServerTokens studioTokens;
    StudioServerCalls studioCalls;
    StudioServerDeviceKey studioKey;
    StudioServerLicence studioLicence;

    // What happens by itself.
    /// Every part that keeps data for a player, walked at an anonymous start, a merge and a deletion. A new owner of player data is added here.
    SharedOwnerRecords sharedRecords;
    std::vector<OwnerData*> owners;
    OwnerErasure erasure;
    Arrival arrival;
    PlayerLifecycle lifecycle;
    ClientTick clientTick;
    BackgroundLoop loop;
    bool backgroundLoop;

private:
    /// The stats mirror, only for a game whose platform services also hold stats.
    std::unique_ptr<StatMirror> makeStatMirror();
    /// The cloud mirror, only for a game whose platform services also hold a cloud.
    std::unique_ptr<CloudMirror> makeCloudMirror();
    Announcements::Deps announcementDeps();
    /// The open session's id, if one is open.
    std::optional<std::string> openSessionId();
    /// The level in play, if any.
    std::optional<std::string> levelInPlay();
    /// The open session's id; with `open`, a session is opened first when none is and sessions are wanted.
    std::optional<std::string> sessionIdFor(bool open);
};
}  // namespace krtu::detail
