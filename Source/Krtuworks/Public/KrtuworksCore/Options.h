#pragma once

#include <chrono>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "KrtuworksCore/Error.h"
#include "KrtuworksCore/Export.h"
#include "KrtuworksCore/Http.h"
#include "KrtuworksCore/Json.h"
#include "KrtuworksCore/Mobile.h"
#include "KrtuworksCore/Platforms.h"
#include "KrtuworksCore/Store.h"

namespace krtu
{
/// One environment's sign-in clients in `krtuworks-config.json`.
struct KRTU_API EnvironmentClients
{
    /// The native sign-in client (desktop, mobile, Steam): `<slug>.<env>.native`.
    std::optional<std::string> clientId;
    /// The console sign-in client (device flow): `<slug>.<env>.device`.
    std::optional<std::string> deviceClientId;
    std::optional<std::string> webClientId;
};

/// `krtuworks-config.json`, downloaded from the app's "Credentials" page: nothing secret, only who the app
/// is, what kind of app it is and its players' sign-in clients per environment.
struct KRTU_API AppConfig
{
    std::string appId;
    std::string slug;
    /// GAME, MOBILE_APP, WEB_APP or DESKTOP_APP. The game-only parts (levels, deaths, Steam) stay off in the
    /// other kinds. A file made before the field existed is a game's.
    std::string type = "GAME";
    /// `offline` (default): the first launch plays without a connection. `online`: the very first launch needs the
    /// server (no account yet and nothing kept from it); without it Gate::firstLaunchOffline is set.
    std::string firstLaunch = "offline";
    std::map<std::string, EnvironmentClients> environments;

    /// Reads the file's text; std::invalid_argument when it is not a krtuworks-config.json.
    static AppConfig fromJson(std::string_view text);
};

/// What a call of the game means at the moment it is made: who plays and what time it is.
struct KRTU_API CallMoment
{
    std::optional<std::string> subject;
    std::string createdAt;
    std::int64_t monotonicMs = 0;
};

/// Who plays and which turn of playing this is: `generation` grows each time the player changes, so a player who
/// left and came back is a new turn. An answer made in one turn is handed over only in the same turn.
struct KRTU_API PlayerTurn
{
    std::optional<std::string> subject;
    int generation = 0;
};

/// What the session tells about the device; only the known fields are sent.
struct KRTU_API DeviceInfo
{
    std::optional<std::string> os;
    std::optional<std::string> osVersion;
    std::optional<std::string> model;
    std::optional<std::string> gpu;
    std::optional<int> ramMb;
    std::optional<int> screenWidth;
    std::optional<int> screenHeight;

    Json toJson() const;
};

/// What reading the player's own row of a platform leaderboard found.
enum class PlatformScoreRead
{
    /// The platform could not tell (no answer, the board is not published there): ask again next launch.
    failed,
    /// The platform has no row of this player on the board.
    absent,
    /// The platform has the player's row.
    found,
};

/// The platform's stats, the optional half of what a platform gives the SDK: the server is the record and the
/// SDK sets the platform to the server's values (Steam's user stats). Called from the SDK's threads.
class KRTU_API PlatformStats
{
public:
    virtual ~PlatformStats() = default;
    /// The stat's value on the platform (`type` is `INT` or `FLOAT`); nothing when the platform does not hold it.
    virtual std::optional<double> getStat(const std::string& platformId, const std::string& type) = 0;
    /// Sets the stat on the platform (the value is the platform's already: an INT within 32 bits, a FLOAT in
    /// single precision). False when the platform refuses it (not published there, another type).
    virtual bool setStat(const std::string& platformId, const std::string& type, double value) = 0;
    /// Sends the stats set locally to the platform's servers (Steam's StoreStats).
    virtual void storeStats() = 0;
    /// The player's own row of the named leaderboard on the platform, read once to bring a score the player made
    /// there into the server. Only ever read: the SDK never writes a score to the platform (the server does).
    virtual PlatformScoreRead readOwnScore(const std::string& platformName, std::int64_t& score) = 0;
};

/// A file in the platform's cloud.
struct KRTU_API PlatformCloudFile
{
    std::string data;
    /// When it was last written, Unix seconds; 0 when the platform does not tell.
    std::int64_t writtenAt = 0;
};

/// The platform's per-player cloud (Steam Cloud), the optional half of what a platform gives the SDK: the SDK
/// mirrors the app's mirrored slots there (the server is the record; only a slot's current version is on the
/// platform). Called from the SDK's threads.
class KRTU_API PlatformCloud
{
public:
    virtual ~PlatformCloud() = default;
    /// Whether the player and the game have the platform's cloud on (Steam: the account's and the app's setting).
    virtual bool enabled() = 0;
    /// The file of that name in the platform's cloud, or nothing when there is none. A file that is there but
    /// could not be read throws a retryable Error (`platform_read_failed`): it never reads as absent.
    virtual std::optional<PlatformCloudFile> readFile(const std::string& name) = 0;
    /// Writes the file; false when the platform refused it (no room, an error).
    virtual bool writeFile(const std::string& name, const std::string& data) = 0;
    /// The bytes still free for this player and game in the platform's cloud; nothing when the platform does not tell.
    virtual std::optional<std::int64_t> availableBytes() = 0;
};

/// The platform client's own answer to "does the player own this product", the optional half of what a platform gives
/// the SDK (Steam's `BIsSubscribedApp` for a DLC's AppID). The server's answer comes first; this one stands in when the
/// server did not check in this launch. Called from the SDK's threads.
class KRTU_API PlatformOwnership
{
public:
    virtual ~PlatformOwnership() = default;
    /// True or false as the platform client says; nothing when it cannot tell (the platform client is not running).
    virtual std::optional<bool> ownsProduct(const std::string& platformProductId) = 0;
};

/// One licence of the player in this app: the game itself (sku `base`) or one of its DLCs (the DLC's product key).
struct KRTU_API Entitlement
{
    std::string sku;
    std::string source;
    /// `ACTIVE`, `REVOKED` (owned before, refunded or the sharing ended), or empty: the server never saw a licence
    /// (a DLC the player never owned).
    std::string status;
    /// The platform's id the licence is read for (a Steam AppID); empty when the server has none.
    std::string platformProductId;
    /// The server checked it with the platform in this launch (the session's answer).
    bool checked = false;
};

/// The platform's rich presence, the optional half of what a platform gives the SDK: the text friends see about
/// what the player is doing (Steam's rich presence keys). Called from the SDK's threads, one write at a time.
class KRTU_API PlatformPresence
{
public:
    virtual ~PlatformPresence() = default;
    /// Sets one key; false when the platform refuses it (no such service, a key or value past the platform's limits).
    virtual bool setRichPresence(const std::string& key, const std::string& value) = 0;
    /// Removes every key the SDK set.
    virtual void clearRichPresence() = 0;
};

/// What Client::setPresence did. `reason` says why `applied` is false: no_platform, not_game, module_disabled,
/// hidden, unknown_state, param_missing, states_unknown or platform_rejected.
struct KRTU_API PresenceResult
{
    bool applied = false;
    std::string reason;
};

/// The platform's answer to a real-money purchase (Steam: the overlay's `MicroTxnAuthorizationResponse_t`), the optional
/// half of what a platform that sells gives the SDK. The answer is heard from the start and kept for a while, so one that
/// comes before the game asks is not lost. Called from the SDK's threads.
class KRTU_API PlatformPurchases
{
public:
    virtual ~PlatformPurchases() = default;
    /// False when the platform cannot sell here (Steam: the game's AppID is unknown); a purchase is then refused with
    /// `platform_not_supported`.
    virtual bool canSell() = 0;
    /// The player's answer for the platform order `orderId`: true approved, false declined, nothing when none came within
    /// `wait` or `cancel` was cancelled.
    virtual std::optional<bool> waitAuthorization(const std::string& orderId, std::chrono::milliseconds wait, const CancelToken& cancel) = 0;
};

/// What a platform gives the SDK. The Steam module implements
/// it; a platform without one passes nothing. Called from the SDK's threads.
class KRTU_API PlatformServices
{
public:
    virtual ~PlatformServices() = default;
    /// The platform's rich presence when it has one, else null (the default); same RTTI-free stand-in as stats().
    virtual PlatformPresence* presence() { return nullptr; }
    /// The platform's stats when it has them, else null (the default). The core is built without RTTI, so
    /// this accessor stands where the Unity package asks whether the services also implement IPlatformStats.
    /// The returned object lives as long as these services.
    virtual PlatformStats* stats() { return nullptr; }
    /// The platform's cloud when it has one, else null (the default); same RTTI-free stand-in as stats().
    virtual PlatformCloud* cloud() { return nullptr; }
    /// The platform client's own ownership answer when it has one, else null (the default); same RTTI-free stand-in as stats().
    virtual PlatformOwnership* ownership() { return nullptr; }
    /// The platform's purchase answers when it sells, else null (the default); same RTTI-free stand-in as stats().
    virtual PlatformPurchases* purchases() { return nullptr; }
    /// The name this adapter answers to. An adapter that does not say is a 1.2.0 one, and the only 1.2.0 adapter was Steam's.
    virtual std::string platformName() const { return "STEAM"; }
    /// A fresh web API ticket for the `krtuworks-id` identity (Steam's GetAuthTicketForWebApi, hex), or nothing.
    virtual std::optional<std::string> webApiTicket() = 0;
    /// A fresh, single-use web API ticket made for `identity` (Steam's GetAuthTicketForWebApi, hex), or nothing: the licence proof a game hands its own
    /// server. A platform that gives tickets overrides it; nothing by default.
    virtual std::optional<std::string> webApiTicketFor(const std::string& identity) { (void)identity; return std::nullopt; }
    /// A ticket webApiTicket() gave that was never sent to the server (the call failed before it left): it stops being
    /// valid. A ticket that was sent is never cancelled here. Nothing by default.
    virtual void cancelWebApiTicket(const std::string& ticket) { (void)ticket; }
    /// The platform's ids of the achievements the player has unlocked there.
    virtual std::vector<std::string> unlockedAchievements() = 0;
    /// Unlocks an achievement on the platform by its platform id.
    virtual void unlockAchievement(const std::string& platformId) = 0;
    /// Takes an achievement back on the platform by its platform id (support took it back here).
    virtual void clearAchievement(const std::string& platformId) = 0;
};

struct KRTU_API Options
{
    AppConfig config;
    /// TEST or LIVE.
    std::string environment = "LIVE";
    /// The platform's name, one of Platforms::names() (STEAM, EPIC, XBOX, PLAYSTATION, NINTENDO, IOS, ANDROID, WEB, WINDOWS, MACOS, LINUX, or a
    /// platform a module added). A name nobody added is passed on as it is and has no platform traits.
    std::string platform = "WINDOWS";
    /// What the platform's name means to the SDK.
    PlatformDescriptor traits() const { return Platforms::traits(platform); }
    /// The app's own version label (`1.4.2+381`), sent with every call.
    std::string build;
    std::optional<std::string> clientId;
    /// Queues, the remote config, meta; a store in memory when none is given.
    std::shared_ptr<KeyValueStore> store;
    /// The platform's secret storage (tokens and the device key). Required.
    std::shared_ptr<KeyValueStore> secrets;
    /// Required: the core makes no network connection of its own.
    std::shared_ptr<HttpTransport> http;
    std::shared_ptr<PlatformServices> platformServices;
    /// The platform's own store, ad networks and game identity; nothing where the platform has none. Without the store,
    /// store purchases are refused (`platform_not_supported`); without an ad bridge, no ad is shown; without the game
    /// identity, the session opens without a platform proof. Each ad bridge speaks for one network and shows the placements
    /// the server gives to that network.
    std::shared_ptr<IMobileStoreBridge> storeBridge;
    std::vector<std::shared_ptr<IAdsBridge>> adsBridges;
    std::shared_ptr<IPlatformIdentityBridge> identityBridge;
    /// The platform's device proof (iOS, Android); without it, Client::studioLicenceProof() answers `licence_proof_unavailable` there.
    std::shared_ptr<IDeviceProofBridge> deviceProofBridge;
    /// With an identity bridge, a launch with nobody signed in (and no player who signed out on purpose since their last sign-in) tries
    /// Client::signInWithPlatform once, quietly, before any guest is made: a player whose Game Center or Play Games account is linked to a
    /// Krtuworks ID plays as that account; any other answer leaves the launch as it was.
    bool autoPlatformSignIn = true;
    std::optional<DeviceInfo> device;
    /// The player's language tag (`tr`, `pt-BR`).
    std::optional<std::string> locale;
    /// Opens a session and keeps it alive.
    bool sessions = true;
    /// How often Client::samplePosition tells where the player is, in whole seconds (1-600).
    int positionSampleSeconds = 10;
    std::string idOrigin = "https://id.krtuworks.com";
    std::string devOrigin = "https://dev.krtuworks.com";
    /// The background work (heartbeats, sending every 30 s, the remote config every 5 min) on a thread of the
    /// SDK's own; off, the owner calls Client::tick() about once a second (tests do).
    bool backgroundLoop = true;
    /// How the SDK waits (polling a console's code, a save still being written); by default it sleeps in short
    /// slices and stops when the token is cancelled (throws Cancelled).
    std::function<void(std::chrono::milliseconds, const CancelToken&)> delay;
    /// The device's wall clock in Unix ms; by default the system clock (tests move their own).
    std::function<std::int64_t()> wallClockMs;
    /// How long a slot fill left without a terminal answer (the app was closed before the server answered) may still be sent again on a
    /// later start, in milliseconds (10 minutes); an older one is dropped and the inventory read again.
    std::int64_t pendingFillMaxAgeMs = 600000;
};
}  // namespace krtu
