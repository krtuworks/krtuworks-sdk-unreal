#pragma once

#include "KrtuworksCore/Export.h"

#include <chrono>
#include <cstdint>
#include <exception>
#include <functional>
#include <limits>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <type_traits>
#include <vector>

#include "KrtuworksCore/Error.h"
#include "KrtuworksCore/Json.h"
#include "KrtuworksCore/StudioServerTypes.h"
#include "KrtuworksCore/Types.h"

namespace krtu
{
/// The Krtuworks SDK's core: one instance per app and environment, the rules of the JS package
/// (krtuworks-sdk-js/src/client.ts) and the Unity package with the native sign-ins (system browser + loopback, a
/// phone's own scheme, a console's code, Steam). Every call blocks until it is done and may be made from any
/// thread; the Unreal layer runs them off the game thread and hands the results back to it.
class KRTU_API Client
{
public:
    /// The terms a new guest accepts on the age screen (Krtuworks ID Terms + Privacy, the versions this SDK shows).
    static constexpr const char* currentTerms = "TERMS:v1 PRIVACY:v2";

    /// Makes the SDK ready: the player and the remote config this device kept; then, in the background, what
    /// follows a player's arrival (queues, session, unfinished saves) and the server's config.
    static std::unique_ptr<Client> initialize(Options options);
    ~Client();
    Client(const Client&) = delete;
    Client& operator=(const Client&) = delete;

    // ── Who plays ────────────────────────────────────────────────────────

    std::optional<Player> player() const;
    /// The moment of a call made now: the player and the time. A layer that runs the game's calls on another
    /// thread takes it when the game calls and runs the call inside atMoment, so a write made before a player
    /// switch stays with the first player and keeps the time it was made.
    CallMoment callMoment() const;
    /// Runs `call` (this thread's calls on this client) as of `moment`.
    void atMoment(const CallMoment& moment, const std::function<void()>& call);
    /// Who plays now and in which turn: a layer that hands an answer to another thread keeps the turn and hands
    /// the answer over only while it lasts. Inside the link reminder, bug fixed, platform link and platform save
    /// conflict handlers, callMoment().subject names the player the notice is about.
    PlayerTurn playerTurn() const;
    const std::string& environment() const;
    /// GAME, MOBILE_APP, WEB_APP or DESKTOP_APP, from krtuworks-config.json.
    const std::string& appType() const;

    /// The player changed: signed_in · guest · signed_out · merged · deletion_pending · sanctioned. Called on the
    /// SDK's thread that made the change; it must not wait for the SDK.
    void setIdentityChangedHandler(std::function<void(const IdentityChange&)> handler);
    /// Called right before another player (or nobody) takes over, while the earlier player still plays, on the
    /// SDK's thread that makes the change; the change waits for it. An engine layer clears here what it told the
    /// engine about the player (the crash reporter's session and statistics choice), so nothing written after
    /// the change can be told as the earlier player's. It is given the leaving player's turn. Keep it short; it
    /// must not call the SDK.
    void setPlayerChangingHandler(std::function<void(const PlayerTurn& leaving)> handler);
    /// A merged account's waiting queues moved to the signed-in player (after the server confirmed the merge).
    void setMergeSettledHandler(std::function<void(const MergeSettlement&)> handler);
    /// A guest has something to lose (first_achievement, first_save or play_time) and the app's `linkReminder`
    /// setting says it is time: the game shows its own prompt and, if the player agrees, starts a sign-in.
    /// Remote config `linkReminder`: `{ enabled, afterMinutes, everyDays }` (default on, 30, 3).
    void setLinkReminderHandler(std::function<void(const std::string& reason)> handler);

    /// Plays as a guest on this device; a new guest needs the age screen's answers (birth date `yyyy-MM-dd`,
    /// currentTerms). On Steam (games only) the Steam account's player.
    Player signInAsGuest(const std::optional<std::string>& birthDate = std::nullopt, const std::optional<std::string>& acceptedTerms = std::nullopt);
    /// Starts again as a new guest after `signInAsGuest` was refused with `device_key_refused` (the server would not open this device's guest and the
    /// player chose to leave it): the device's key is dropped, the next `signInAsGuest` is a new guest and needs the age screen. The old guest account
    /// stays on the server (a Krtuworks ID linked to it still opens it), and what the device kept for it stays on the device. Pass `details()["keyThumbprint"]` and
    /// `details()["keyAttempt"]` of that error as `refusedKey` and `refusedAttempt` when the choice was made on a screen that may have stood open while another client moved on:
    /// the key is dropped only while the device still holds that key and nothing tried it after that refusal (a guest opened with it, a newer refusal), otherwise nothing changes
    /// and the next `signInAsGuest` takes up the guest the device has now. Without them the last refusal this client threw is used.
    void startNewGuest(const std::optional<std::string>& refusedKey = std::nullopt, const std::optional<std::int64_t>& refusedAttempt = std::nullopt);
    /// Desktop sign-in with Krtuworks ID (RFC 8252): `openBrowser(url)` opens the system browser; the call
    /// returns when it came back to this app. A guest playing here is carried along unless `carryGuest` is false;
    /// if the guest cannot be carried (offline, refused) nothing starts and it throws `guest_carry_failed`.
    Player signInWithBrowser(const std::function<void(const std::string& url)>& openBrowser, const CancelToken& cancel = CancelToken(), bool carryGuest = true);
    /// The scheme a phone app registers so the sign-in page can come back to it (`com.krtuworks.<slug>`).
    std::string appScheme() const;
    /// Phone sign-in: `authenticate(url, scheme, cancel)` is the platform's authentication session; it opens
    /// `url` and returns the address the browser came back to on `scheme`.
    Player signInWithApp(const std::function<std::string(const std::string& url, const std::string& scheme, const CancelToken& cancel)>& authenticate,
                         const CancelToken& cancel = CancelToken(), bool carryGuest = true);
    /// Finishes a sign-in from the address the browser came back to (a phone app the system closed while the
    /// browser was open, started again by that address).
    Player completeSignIn(const std::string& callbackUrl);
    /// A console's or TV's sign-in: show the code and the address, then finishDeviceLink.
    DeviceLink startDeviceLink(const std::optional<std::string>& deviceName = std::nullopt);
    /// Waits until the player approved the code on another device.
    Player finishDeviceLink(const DeviceLink& link, const CancelToken& cancel = CancelToken());
    /// Sends what is queued, ends the session and forgets the player. Whom it signs out is fixed when it starts: a player who signs in while the queue is being sent stays signed in, with their session.
    void signOut();
    /// Waits for the work that follows a player's arrival (tests, or a game that wants to know it is done), and for the arrival of a sign-in that work makes
    /// (the launch's own sign-in with the game service). Called from an identity listener or the SDK's own worker, it does not wait for the work that called it.
    void ready();

    // ── Telemetry ────────────────────────────────────────────────────────

    /// Records an event (a ready-made family like `screen_view` or `economy`, or the app's own type) with an
    /// object of data. Nothing is made when its module is off, the owner switched this build's telemetry off,
    /// or the player turned statistics off. Returns whether the event was kept. std::invalid_argument for a
    /// type outside the grammar (a lowercase letter, then lowercase letters, digits and _; at most 64).
    bool track(const std::string& type, const Json& data = Json(), const std::optional<EventPosition>& position = std::nullopt, const std::optional<int>& schemaVersion = std::nullopt);
    /// A level starts: the SDK counts the attempt and its times and deaths. Levels and deaths are for games only.
    void levelStart(const LevelRef& level);
    void levelComplete(const std::optional<double>& score = std::nullopt);
    void levelFail(const std::optional<double>& score = std::nullopt);
    void levelQuit();
    void levelCheckpoint(const std::string& name);
    void levelRestart();
    /// A death, counted toward the level in play and told with its place.
    bool death(const std::string& cause, const std::optional<std::string>& enemy = std::nullopt, const std::optional<EventPosition>& position = std::nullopt);
    /// Where the player is now: call it as often as the game likes (every frame is fine). At most one `position_sample`
    /// goes out per `positionSampleSeconds` of active play, carrying the seconds since the one before, with the level in
    /// play. Games only, with the positions module on; returns whether a sample was kept. A position without an area
    /// or with a number that is not finite throws std::invalid_argument.
    bool samplePosition(const EventPosition& position);
    /// An error the game caught, as the errors family tells it (kind: exception, crash, assert, other).
    bool error(const std::string& message, const std::string& kind = "exception", const std::optional<std::string>& fingerprint = std::nullopt, bool handled = true);
    bool error(const std::exception& err, const std::string& kind = "exception", const std::optional<std::string>& fingerprint = std::nullopt, bool handled = true);

    // ── Bug reports ──────────────────────────────────────────────────────

    /// The categories of a bug report, the same menu in every app.
    static const std::vector<std::string>& bugCategories();
    /// A bug report from the player. The SDK adds the platform, build, device, language, level in play, frame
    /// rate, the last 50 events and the log lines. The report is kept on this device first and sent when it can
    /// be, its screenshot right after it; a player sends at most 5 an hour and 20 a day in an app. Throws
    /// `module_disabled` when the owner turned bug reports off, `too_many_reports` when 20 wait on the device,
    /// std::invalid_argument when the input can never be taken. Returns the report's id on this device.
    std::string reportBug(const BugReportInput& input);
    /// A line for the bug and crash reports' log (kept in memory, the last 32 KB / 64 KB; sent only inside a report the player makes, a crash's only with statistics on).
    void log(const std::string& message);
    /// The player's bug reports in this app, newest first, with their status and the build a fix shipped in.
    std::vector<BugReportView> myBugReports();
    /// Called for each of the player's reports fixed since the app last looked (at a player's arrival, and on
    /// myBugReports): the game may tell the player "fixed in <fixedIn>". It must not wait for the SDK.
    void setBugFixedHandler(std::function<void(const BugReportView&)> handler);
    /// setBugFixedHandler for a game that hands the fix on (to another thread): `receiver` returns whether the fix
    /// reached the player; false keeps it to tell on the next look. Replaces the handler.
    void setBugFixedReceiver(std::function<bool(const BugReportView&)> receiver);

    // ── Crash reports ────────────────────────────────────────────────────

    /// A crash the game caught or the engine layer saw (an ensure, a hang): kept on this device first and sent when it
    /// can be. The crash itself (type, message, frames, device, memory, build, session) always goes; the level, the
    /// place, the last events and log lines, the picture and the frames before it only while the player's statistics
    /// are on. The core never walks a stack: the caller names the frames. Fatal crashes go through the engine's crash
    /// reporter. Returns the report's id on this device, or nothing when the crashReports module is off, the same
    /// crash came less than a minute ago, or 50 wait. std::invalid_argument for a kind the game cannot report.
    std::optional<std::string> reportCrash(const CrashInput& input);
    std::optional<std::string> reportCrash(const std::string& type, const std::string& message, const std::vector<CrashFrame>& frames = {}, bool handled = true,
                                           const std::optional<std::string>& level = std::nullopt, const std::optional<EventPosition>& position = std::nullopt);
    /// The crash issues the player ran into in this app, newest first, with the build a fix shipped in.
    std::vector<CrashIssueView> myCrashes();
    /// Called for each crash issue of the player fixed since the app last looked (at a player's arrival and on myCrashes).
    void setCrashFixedHandler(std::function<void(const CrashIssueView&)> handler);
    /// setCrashFixedHandler for a game that hands the fix on (to another thread): `receiver` returns whether the fix
    /// reached the player; false keeps it to tell on the next look. Replaces the handler.
    void setCrashFixedReceiver(std::function<bool(const CrashIssueView&)> receiver);
    /// How the last launch ended when it ended without closing in front of the player; nothing after a clean end.
    /// It is reported (out of memory) only with the low-memory evidence in its marker, otherwise only told here.
    std::optional<CrashedLastTime> crashedLastTime() const;
    /// Called for an earlier launch's crash found some seconds into this run (`late` is true): the launch was still seen alive when this one started (a
    /// relaunch within 30 seconds of its end) and was judged once its time was up. The moment to ask the player or to start in a safe mode has passed. A
    /// crash `crashedLastTime` already knew from the start is not told again. Called on a thread of the SDK's own; it must not wait for the SDK.
    void setCrashedLateHandler(std::function<void(const CrashedLastTime&)> handler);
    /// What the engine layer lines its own capture up with (read it about once a second).
    CrashSetup crashSetup() const;
    /// Whose a crash is, read where it happens (any thread): put it in CrashInput::context when the report is made later.
    CrashContext crashContext() const;
    /// The device's memory as the game knows it; `lowMemory` is a warning that the device ran low: a launch that ends within a minute of the last warning is reported as out of memory.
    void noteCrashMemory(const CrashMemory& memory);
    /// A frame of the screen (a JPEG, at most 640 px on its long edge) for the ring of the last 15 seconds that goes
    /// with a crash report; ignored while pictures are not wanted (see crashSetup().media).
    void addCrashFrame(const std::string& image);

    // ── Other players ────────────────────────────────────────────────────

    /// The reasons a profile picture is reported for: SEXUAL, HATE, VIOLENCE, IMPERSONATION, SPAM, OTHER.
    static const std::vector<std::string>& avatarReportReasons();
    /// Reports another player's profile picture: `subject` is the id the app knows them by (another player of
    /// this app, e.g. from the game's server), `reason` one of avatarReportReasons(), an optional note of at most
    /// 300 characters. Krtuworks reviews it; the reporter is never told an outcome. Once per player and picture
    /// (true = reported already), at most 10 a day (`too_many_reports`). Needs a connection: nothing waits on the
    /// device. Throws std::invalid_argument when it can never be taken.
    bool reportAvatar(const std::string& subject, const std::string& reason, const std::string& note = "");

    /// The player's statistics choice in this app (on by default). Off: no event is made or kept.
    bool getTelemetryOptOut();
    void setTelemetryOptOut(bool optOut);

    // ── Progress ─────────────────────────────────────────────────────────

    /// Adds to a SUM stat. Kept on the device until the server has it; never lost, never counted twice.
    void incrementStat(const std::string& key, double by = 1);
    /// Reports a value to a MAX, MIN or LATEST stat.
    void setStat(const std::string& key, double value);
    /// Submits a score to a leaderboard. Kept on the device until the server has it, like a stat: never lost,
    /// never counted twice (the board's own rule decides what a new score does to the stored one). `details` are
    /// 1 to 64 bytes the game keeps with the score. std::invalid_argument for a key that is none, a value of
    /// 10^15 or more, or details of another size. While the owner has the leaderboards module off, the score waits.
    void submitScore(const std::string& key, std::int64_t value, const std::optional<std::string>& details = std::nullopt);
    /// The app's leaderboards in `locale` (else the SDK's) with the player's own score and rank. 403 `module_disabled`
    /// while the leaderboards module is off.
    std::vector<LeaderboardView> getLeaderboards(const std::optional<std::string>& locale = std::nullopt);
    /// A leaderboard's rows in its order. `scope`: `global` reads from `offset`; `around` centres the page on the
    /// player (offset 0). `limit` is 1 to 100. Names are Krtuworks usernames.
    /// `period` names a finished period of a board that starts over (from getLeaderboardPeriods): its archived top
    /// 1000; nothing reads the current one. std::invalid_argument for an empty period.
    LeaderboardPage getLeaderboardEntries(const std::string& key, const std::string& scope = "global", int limit = 25, int offset = 0,
                                          const std::optional<std::string>& period = std::nullopt);
    /// The finished periods of a board that starts over (a board that never does has none), the latest first; `limit` is 1 to 100.
    LeaderboardPeriods getLeaderboardPeriods(const std::string& key, int limit = 25, int offset = 0);
    /// Unlocks an achievement here (kept until the server has it) and on the platform when its id there is known.
    void unlockAchievement(const std::string& key);
    /// The app's stats and achievements with the player's values (names in the SDK's locale where the app has them).
    ProgressView getProgress();
    /// Lines achievements up with the platform's (Steam): what the platform has is unlocked here, and what this
    /// player has here is unlocked there. Runs once per player and launch on its own; call it after a platform sign-in.
    PlatformSyncResult syncPlatformAchievements();
    /// The platform account (Steam) the open session proved and whether this player mirrors with it; empty when none was proved.
    std::optional<PlatformLink> platformLink() const;
    /// The player's answer, from the game's own dialog, for the Steam account the session proved while it waits
    /// (PENDING_CONSENT, see setPlatformLinkNoticeHandler): allowed, the progress mirrors with it in every game (the
    /// achievements line up at once); refused, it is never asked again (the account site at id.krtuworks.com/apps
    /// changes either). Nothing waiting: throws `consent_not_pending`, nothing sent.
    PlatformLink answerPlatformConsent(bool allow);
    /// Signs in as the Krtuworks ID the phone's game identity (Game Center on iOS, Play Games on Android) is linked to,
    /// with the proof the identity bridge of the options makes. Throws `platform_identity_unavailable` (no bridge, or the
    /// player is not signed in to the game service), `platform_identity_not_linked` (no Krtuworks ID is linked: sign in
    /// with the Krtuworks ID page instead) or `platform_identity_not_configured` (the studio did not set this provider up).
    Player signInWithPlatform();
    /// The platform accounts the player mirrors with in this app (`GET /v1/me/platform-links`).
    std::vector<PlatformLink> platformLinks();
    /// The player's answer for the platform account `platformAccountId` waiting for it; the link as it stands after.
    /// Needs the open session (the account must be the one it proved).
    PlatformLink answerPlatformLinkConsent(const std::string& platform, const std::string& platformAccountId, bool allow);
    /// Removes the player's platform account from every app of the player; true when it was removed. Needs the open session.
    bool removePlatformLink(const std::string& platform, const std::string& platformAccountId);
    /// Called at a player's arrival when the Steam account the session proved is not mirrored and the game
    /// should say why: PENDING_CONSENT (ask the player, then answerPlatformConsent), LIMIT (a game uses at most
    /// two Steam accounts: remove one at id.krtuworks.com/apps), MISMATCH (the account belongs to another
    /// Krtuworks ID). platformLink() says the same at any time. It must not wait for the SDK.
    void setPlatformLinkNoticeHandler(std::function<void(const PlatformLink&)> handler);
    /// The platform cloud (Steam Cloud) holds a copy of a mirrored SAVE or PROFILE slot that differs from the server's,
    /// and nothing tells which is newer (the first time this device compares them, or both moved since). The copy
    /// waits on the server; the game asks the player which to keep and calls resolveFile (`keep`: the chosen
    /// version's id, `current`: `server.id`). Told once per waiting copy and launch; nothing in that slot is
    /// mirrored until the player chose. It must not wait for the SDK.
    void setPlatformSaveConflictHandler(std::function<void(const PlatformSaveConflict&)> handler);
    /// Lines the platform's cloud (Steam Cloud) up with the mirrored slots now. It runs on its own when a mirrored
    /// session starts, after each save of a mirrored slot and after the player's choice; a copy that waits for the
    /// player is told through setPlatformSaveConflictHandler. Never throws: a platform failure leaves the slot alone.
    void syncPlatformFiles();
    /// Progress the server refused for good (a retired stat, a wrong value): for the game's own diagnostics.
    std::vector<ProgressRefusal> progressRefusals() const;

    // ── What the player owns (the game and its DLCs) ─────────────────────

    /// The player's licences as the server last said them (kept on this device, so an earlier launch's answer is here
    /// when the server cannot be reached): the game (sku `base`) first, then the DLCs. `checked` marks what the server
    /// confirmed with the platform in this launch. Empty for an app that is not a game.
    std::vector<Entitlement> entitlements();
    /// Asks the server for the stored licences now (`GET /v1/me/entitlements`) and keeps the answer. Throws when the server cannot be reached.
    std::vector<Entitlement> refreshEntitlements();
    /// Whether the player owns the DLC with this product key. The server's answer for this launch first (its check of
    /// the session's Steam ticket); when the server could not check, the platform client's own answer (Steam took the
    /// money, so Steam is authoritative); without that, the last answer the server gave on an earlier launch. False for
    /// an unknown key and for an app that is not a game.
    bool ownsDlc(const std::string& key);

    // ── Economy ──────────────────────────────────────────────────────────

    /// `GET /v1/me/economy`: the player's slots, waiting slot items, wallets (balances as decimal text: show them as they are,
    /// never do arithmetic on them), what they own and the season. Kept on this device for offline showing.
    EconomyInventory economyInventory();
    /// The copy of the inventory kept on this device (`stale` true: for showing only), or nothing when there is none for this player.
    std::optional<EconomyInventory> economyKeptInventory();
    /// Called with the inventory each time a server answer replaced the copy kept on this device (from the SDK's thread,
    /// as a call of the player it is for).
    void setEconomyChangedHandler(std::function<void(const EconomyInventory&)> handler);
    /// `GET /v1/me/economy/catalog`: every product with its contents and, for a linked Steam session, the offer for the
    /// player's wallet; without one every product says why it has no offer (`unavailable`).
    EconomyCatalog economyCatalog();
    /// The whole real-money purchase on Steam: opens it, waits for the overlay's answer, sends it, and follows a processing
    /// purchase for a minute. Ends with the purchase's final status, or PENDING when the result is not known yet (the next
    /// launch settles it, purchases() reads it). `offer_changed` comes back with the new offer in the error's details and
    /// is not tried again. One flow per player at a time: a second call while one runs throws `purchase_in_progress`
    /// without asking the server. When the player changes during the flow it throws `context_changed` and Steam's answer
    /// is not sent with another sign-in. Blocks for as long as Steam's overlay is open: call it off the game thread.
    PurchaseResult purchase(const std::string& productKey, const std::string& offerId, const std::optional<std::string>& language = std::nullopt);
    /// `POST /v1/me/economy/purchases`: opens a purchase (the same `requestId` answers the same purchase).
    Purchase startPurchase(const std::string& productKey, const std::string& offerId, const std::string& requestId, const std::optional<std::string>& language = std::nullopt);
    /// The Steam overlay's answer (MicroTxnAuthorizationResponse_t) for a purchase.
    Purchase sendAuthorization(const std::string& purchaseId, const std::string& steamOrderId, bool authorized);
    /// The server asks Steam and settles the purchase.
    Purchase syncPurchase(const std::string& purchaseId);
    /// The server asks Steam first; a purchase the player approved completes instead of being cancelled.
    Purchase cancelPurchase(const std::string& purchaseId);
    /// One purchase of the player (the server does not ask Steam for it).
    Purchase getPurchase(const std::string& purchaseId);
    /// The player's purchases, newest first (`limit` 1-50).
    std::vector<Purchase> purchases(int limit = 20);
    /// Buys a slot item with currency into the empty slot `index` (the number the player sees) of the slot group `group` (a slot is its group
    /// and its number), for the slot version the last inventory read showed (read first when this player has none kept). A slot version is filled once: a repeat of a
    /// fill whose answer was lost is answered `replayed` and charged nothing. `slot_version_stale` reads the inventory
    /// again before it is thrown. std::invalid_argument for a slot the inventory does not have.
    SlotFillResult fillSlot(int index, const std::string& itemKey, const std::string& group = "default");
    /// The player pays an item's price in currency (`POST /v1/me/economy/items/{key}/buy`). `qty` (1 or more, default 1) is for a
    /// consumable item; a permanent item is bought once (`already_owned`). The call gets one request id; when its answer is lost it is
    /// sent again with the same id, so the server charges once and answers the stored result (`replayed`). The kept inventory is read
    /// again afterwards, so the change handler shows the balance and the count as they are now. std::invalid_argument for a `qty` below 1.
    ItemBuyResult buyItem(const std::string& itemKey, std::optional<int> qty = std::nullopt);
    /// The player uses up `qty` of a consumable item they hold (`POST /v1/me/economy/items/{key}/consume`); sent again with the same
    /// request id when its answer is lost, like buyItem. std::invalid_argument for a `qty` below 1.
    ItemConsumeResult consume(const std::string& itemKey, int qty);
    /// Every choice an ordered order offers (`WAIT`, `REFUND`) and every record of the store's refund sheet a game reports; a value outside them is refused with
    /// std::invalid_argument and nothing is sent.
    static const std::vector<std::string>& orderedChoices();
    static const std::vector<std::string>& refundPageEvents();
    /// The player's ordered orders (products prepared by hand after payment) of this app and environment, newest first (`GET /v1/me/economy/ordered`, at most 50).
    std::vector<OrderedOrder> orderedOrders();
    /// `WAIT` (changeable) or `REFUND` (final) once the extra days passed. A choice the order does not offer now throws `choice_not_offered`; the error's details `choices` names what is open.
    OrderedChange chooseOrdered(const std::string& id, const std::string& choice);
    /// The player allows (or withdraws) the store being told the order was not delivered; a store that does not ask throws `consent_not_asked`.
    OrderedChange setOrderedRefundConsent(const std::string& id, bool consent);
    /// Reports what happened on the store's own refund sheet, which the game opens itself (RefundPageEvent). A store the server refunds itself throws
    /// `refund_page_not_used`; `CANCELED` with no open sheet throws `refund_page_not_open`.
    OrderedOrder reportOrderedRefundPage(const std::string& id, const std::string& event);
    /// Blocks until this launch's settling of unfinished purchases has run (tests and tools; a game does not need it).
    void waitPurchaseRecovery();

    // ── Mobile store and ads (iOS and Android; the bridges come in Options) ──

    /// `purchase`, `syncPurchase` and the catalog also serve a phone's store: with a store bridge `purchase` opens the purchase on
    /// the server, buys in the store, sends the transaction and finishes it with the server's receipt, and ends `COMPLETED`,
    /// `CANCELED` (the player closed the store's sheet; nothing is sent), `AWAITING_APPROVAL` (the store waits for someone's
    /// approval) or `PENDING` (the next launch settles it). A transaction that got no receipt stays unfinished in the store and
    /// is sent again at every launch. Without a bridge, or off a phone, they throw `platform_not_supported`; server codes such as
    /// `store_not_configured` come through unchanged so the game can show "purchases are not available yet".
    ///
    /// The store's own products (`CatalogProduct::storeProductId`) with the store's prices. Throws `platform_not_supported` without a store bridge.
    std::vector<StoreProduct> storeProducts();
    /// The store's country; empty when it does not tell.
    std::string storeStorefront();
    /// Sends a store transaction for a purchase (`POST /v1/me/economy/purchases/:id/proof`) and, when the server's answer carries
    /// its receipt, finishes the transaction. `purchase` does this itself; this is for a game that buys through its own store code.
    Purchase submitStoreProof(const std::string& purchaseId, const StoreProof& proof);
    /// Sends the store's unfinished and past transactions to the server (a new device, a reinstall) and finishes the ones it grants.
    std::vector<StoreRestoreEntry> restoreStorePurchases();
    /// A purchase sold twice (`Purchase::duplicate` action `REQUEST_REFUND`): opens the store's refund request, only on the player's action.
    Purchase beginStoreRefundRequest(const std::string& purchaseId);
    /// Called once per purchase and launch when a purchase was sold twice and the player can ask the store for the money back
    /// (from the SDK's thread, as a call of the player it is for). The game opens its window; it does not open the store's request itself.
    void setDuplicatePurchaseHandler(std::function<void(const Purchase&)> handler);

    /// The player's ad status with the placements and the boost offers. Throws `platform_not_supported` off a phone.
    AdsStatus adsStatus();
    /// The state of one of the player's rewarded tickets (the id of `AdResult::ticketId` or `AdOffer::ticketId`), so a game learns from the
    /// ticket itself whether its reward was paid. Throws `ticket_not_found` when the player has no such ticket.
    AdTicket adsTicket(const std::string& ticketId);
    /// Whether the network's consent rules ask the game to offer a privacy settings entry. Throws `platform_not_supported` off a phone.
    bool adsPrivacyOptionsRequired();
    /// Shows the network's privacy options form, only on the player's action; false when no form was shown.
    bool showAdsPrivacyOptions();
    /// Reports a moment of the game (a level end, a result screen) to a full-screen placement. When the server says an ad is due, the
    /// right is claimed and the ad is shown once; a moment that is not due is `Unavailable` with the reason `no_show`. The same `momentId`
    /// is one moment however often or from wherever it is reported: give each moment an id of its own. `Unavailable` takes no right.
    AdResult adsMoment(const std::string& placement, const std::string& momentId);
    /// The player asks for the fixed reward of a rewarded placement: the server issues a ticket (it counts against the placement's daily
    /// limit from here on, whether or not the ad shows), the ad is shown with the ad unit and verification data of the ticket, and the
    /// outcome is reported. The reward is paid by the server after the ad network confirms the ad to it: read the inventory afterwards.
    /// An ad that cannot be shown is a result, not an exception. `Unavailable` takes no ticket.
    AdResult showRewardedAd(const std::string& placement);
    /// Starts the ad of a boost the app's server announced (`AdOffer::ticketId` of adsStatus): the ticket is claimed (used up whether or not
    /// the ad opens), the ad is shown as for showRewardedAd and the outcome is reported. Start it before `AdOffer::startBy`.
    AdResult showBoostAd(const std::string& ticketId);
    /// What this build can show (the ad bridge's own report; a bridge that is only an IAdsBridge serves full-screen and rewarded ads of AdMob; none without a bridge).
    std::vector<AdCapability> adsCapabilities();
    /// The app opened (`ColdStart`: once when the game starts; `Foreground`: when it comes back) and the placement is an app-open one. Nothing is asked of
    /// the server while another ad is on screen, within the quiet time after one closed, or within the cooldown of the last app-open request; after that
    /// the server decides (its own interval in hours, never the first app open of an account, none while the account is in the full-screen ad-free first period, never together with a full-screen ad). `Unavailable` takes no right.
    AdResult adsAppOpen(const std::string& placement, AppOpenTrigger trigger);
    /// Shows the banner of a banner placement. A banner is outside every frequency cap: nothing is reported or claimed, and it may stay up while a
    /// full-screen ad opens. Showing one again replaces it.
    AdResult showBannerAd(const std::string& placement, BannerPosition position = BannerPosition::Bottom);
    /// Hides (it can be shown again) or removes the placement's banner and reports the impressions the network counted. False when it had none.
    bool hideBannerAd(const std::string& placement);
    bool destroyBannerAd(const std::string& placement);
    /// The screen size changed (a rotation, a window resize): every banner shown is laid out again. Asks nothing of the server.
    void adsScreenSizeChanged();
    /// Checks the banners on screen against the server's ad state and the network's consent and takes down the ones that may no longer show
    /// (the age rule or the app's switch turned ads off, an ad-free right began, consent was withdrawn). The SDK calls it when the inventory changes
    /// and after the privacy options form; a game calls it when it returns to the foreground. Does nothing while no banner is up.
    void refreshBannerAds();
    /// The app-open cooldown (default 30 s) and the quiet time after another ad closed (default 10 s).
    void setAdsAppOpenTimes(std::chrono::milliseconds cooldown, std::chrono::milliseconds quiet);

    // ── Announcements ────────────────────────────────────────────────────

    /// The window's pages for now, in order; none means no window. The first call of the launch takes the launch's own read
    /// if it came within 3 seconds (it is waited for up to then): a later answer opens nothing at the main menu. Every
    /// later call is a new read (a natural pause: back to the main menu), with only announcements that were not a page yet
    /// in this launch. Empty while a gate screen is up, offline (the window never comes from the copy), with the module
    /// off, and for an announcement whose close waits to be sent.
    AnnouncementPopup announcementsPopup();
    /// The "Announcements" section: at most the inbox size, newest first, closed ones included, revalidated with the kept
    /// ETag. Without an answer the kept copy comes back `stale` (its buttons do not work), less what passed its own end,
    /// and nothing once the copy is older than `offlineDays`.
    AnnouncementInbox announcementsInbox();
    /// The unread announcements of the "Announcements" section (0 while the module is off or nobody plays).
    int announcementsUnread();
    /// Called with the badge each time it changes (on the SDK's thread).
    void setAnnouncementsChangedHandler(std::function<void(int)> handler);
    /// The shared settings in force (a larger settingsVersion only).
    AnnouncementSettings announcementSettings();
    /// Asks the server about announcements on screen by id, each `(id, surface)` on its own surface's rule; what was not
    /// answered within `timeoutMs` is left out.
    std::vector<AnnouncementCheck> announcementsCheck(const std::vector<std::pair<std::string, std::string>>& items, std::optional<std::int64_t> timeoutMs = std::nullopt);
    /// The window opened with these pages: each enters this device's record (no page again here within its repeat time)
    /// and an `offered` event is queued. A page is not seen by being offered.
    void announcementsMarkOffered(const std::vector<std::string>& ids);
    /// The player looked at one page of the window (`popup`, once per page and window) or opened one announcement in the
    /// "Announcements" section (`inbox`: it is read, and it never pops up again).
    void announcementsMarkSeen(const std::string& id, const std::string& surface);
    /// The player pressed the announcement's button (after a check said it is still there). The window then closes.
    void announcementsClick(const std::string& id, const std::string& surface = "popup");
    /// The window closed (any way): the pages the player looked at in it never pop up again for them; pages never looked
    /// at are not closed.
    void announcementsClose(const std::vector<std::string>& ids, const std::string& surface = "popup");
    /// Opens the window on `pages` (one window, its pages a carousel): the pages are offered, the first one seen (unless
    /// `markFirstSeen` is false: the ready-made screens pass false and call `show(id)` when the first page is drawn, so a page that
    /// never reached the screen is never seen), and the screen checks them while it is open.
    AnnouncementScreen openAnnouncementWindow(const std::vector<AnnouncementItem>& pages, bool markFirstSeen = true);
    /// Opens the "Announcements" section on `items` (an announcementsInbox() answer; `stale` for its kept copy).
    AnnouncementScreen openAnnouncementInbox(const std::vector<AnnouncementItem>& items, bool stale = false);
    /// Sends the queued announcement events now (flush() sends them with the rest).
    AnnouncementsFlushResult flushAnnouncements();

    // ── Rich presence ────────────────────────────────────────────────────

    /// Tells the platform (Steam) what the player is doing: `key` is one of the states the app declared on the
    /// server, `params` the values of the params that state's line uses. LEVEL (the level in play) and SESSION_MINUTES
    /// (minutes played this session) fill themselves when the game gives none, and a state that uses one is written
    /// again on every heartbeat (LEVEL also when a level starts); a param the state does not declare is dropped. A value
    /// is cut to 256 bytes. Never throws for a refusal: `reason` is no_platform, not_game, module_disabled, hidden
    /// (the player's switch is off), unknown_state, param_missing, states_unknown (the server's states were never
    /// heard) or platform_rejected (the platform refused a key: nothing is left showing).
    PresenceResult setPresence(const std::string& key, const std::map<std::string, std::string>& params = {});
    /// Clears the platform's keys and forgets the state (the group stays, see setPresenceGroup).
    void clearPresence();
    /// The group the player is in (Steam's `steam_player_group` and `steam_player_group_size`), written with every
    /// state and kept across states; no id leaves the group. std::invalid_argument for an empty id, a size without
    /// an id or a size below 1.
    void setPresenceGroup(const std::optional<std::string>& groupId, const std::optional<int>& size = std::nullopt);
    /// The player's switch for showing presence, as the server last said; nothing before it did (or in an app that is not a game).
    std::optional<bool> presenceVisible();
    /// Sets the player's switch on the server. Off clears the platform's keys at once and keeps the state the game
    /// wanted, so on writes it again. Throws `module_disabled` while the presence module is off.
    void setPresenceVisible(bool visible);

    // ── The app's settings, A/B tests, status ────────────────────────────

    void refreshConfig();
    /// The owner's gates for this build: maintenance, a newer minimum version, a switch.
    Gate getGate() const;
    /// The modules the owner left on (all of them until the config says otherwise; in an app the game-only ones are off).
    std::map<std::string, bool> moduleStates() const;
    /// The player's A/B groups; their values take over the config's (value()).
    std::vector<Experiment> refreshExperiments();
    /// A remote config value, the player's A/B group's when one varies it; null when the owner set none.
    Json value(const std::string& key) const;
    /// A remote config value as `T` (bool, an integer type, a floating type, std::string or Json), or
    /// `fallback` when the owner set none or it is not a `T`.
    template <class T>
    T value(const std::string& key, const T& fallback) const
    {
        const Json v = value(key);
        if constexpr (std::is_same_v<T, bool>)
            return v.isBool() ? v.asBool() : fallback;
        else if constexpr (std::is_integral_v<T>)
            return v.isInteger() && v.asInt() >= static_cast<std::int64_t>((std::numeric_limits<T>::min)()) && v.asInt() <= static_cast<std::int64_t>((std::numeric_limits<T>::max)())
                       ? static_cast<T>(v.asInt())
                       : fallback;
        else if constexpr (std::is_floating_point_v<T>)
            return v.isNumber() ? static_cast<T>(v.asDouble()) : fallback;
        else if constexpr (std::is_same_v<T, std::string>)
            return v.isString() ? v.asString() : fallback;
        else
            return v.isNull() ? fallback : T(v);
    }
    Json getStatus();

    // ── The player's card ────────────────────────────────────────────────

    PlayerProfile getProfile();
    /// Writes the named fields of the player's card (a null value clears one).
    PlayerProfile updateProfile(const Json& fields);

    // ── Files ────────────────────────────────────────────────────────────

    SlotList listFiles();
    /// A slot's current version; nothing when `ifNoneMatch` (a version id held) is still current.
    std::optional<FileRead> readFile(const std::string& slot, const std::optional<SaveDevice>& device = std::nullopt, const std::optional<std::string>& ifNoneMatch = std::nullopt);
    /// Saves a new version of a SAVE or PROFILE slot over `baseVersion` (the version the game read, nothing for
    /// an empty slot). Throws `file_conflict` (`details()["current"]`) when another device saved first.
    FileVersion saveFile(const std::string& slot, const std::string& data, const std::optional<std::string>& baseVersion);
    /// Saves a SETTINGS slot (the latest wins), or DEVICE_SETTINGS with this device's id and description. A slot is
    /// written at most once every 30 seconds: a save that comes sooner is kept on the device and the newest content
    /// goes when its turn comes, at the latest when the app pauses or stops; the returned version then has `queued` set.
    /// A refused write (429 `too_many_writes`) is tried again after the server's Retry-After.
    FileVersion saveSettings(const std::string& slot, const std::string& data, const std::optional<SaveDevice>& device = std::nullopt);
    std::vector<WaitingSave> waitingSaves(const std::string& owner);
    FileVersion adoptWaitingSave(const std::string& uploadId, const std::optional<std::string>& baseVersion);
    void discardWaitingSave(const std::string& uploadId);
    /// The player's choice between a slot's version and the one waiting (a merged account's, or the platform cloud's
    /// copy, see setPlatformSaveConflictHandler): keep `keep` over `current` (the one the player saw). A mirrored
    /// slot's kept version then goes to the platform's cloud too.
    FileVersion resolveFile(const std::string& slot, const std::string& keep, const std::string& current);

    // ── A guest's own account (no e-mail, no account site: the device key proves it) ──

    /// Asks to delete this guest account (90 days; signing in as the guest is then only for cancelling or the
    /// data copy). Returns the deletion date.
    std::string requestGuestDeletion();
    std::string cancelGuestDeletion();
    /// The guest's data copy: asks for a new one with `request`; a ready copy comes with a 15-minute download address.
    Json guestDataExport(bool request = false);

    // ── Sending and the app's life ───────────────────────────────────────

    /// Sends what waits: progress first (it must not wait behind telemetry), then crash and bug reports, then events. One send at a time.
    SendResult flush();
    /// What waits on this device for the signed-in player (or the anonymous queue).
    WaitingCounts waiting();
    /// The validator's round (Validator.h): a session opened, kept alive once and ended, every step answered.
    void sessionRound();
    /// Sends again the saves a refusal left waiting (same upload id, same bytes); what became of each.
    std::vector<ResumedUpload> resumeFiles();
    // ── The studio's own server ──────────────────────────────────────────

    /// The narrow token of the player who plays now (Krtuworks ID's `/v1/server-token`): short-lived, valid only at the studio's own server, kept until 30
    /// seconds before it ends. Throws `signed_out`, `context_changed`, or the server's error (`server_audience_not_set` while the studio has not declared its server).
    std::string studioServerToken();
    /// Calls the studio's server at `url` (https; http only for localhost) with the narrow token of the player the call is for. The server's status is the answer,
    /// whatever it is; a 401 makes the next call fetch a new token and is not repeated. Throws `context_changed` when the player changed (nothing is sent, or the
    /// answer is dropped), `invalid_request` for a wrong address or request.
    StudioAnswer studioServerRequest(const std::string& url, const StudioRequest& request);
    /// This device's proof of a challenge the studio's server made (1 to 200 characters of `A-Za-z0-9._~-`, else `invalid_request`). The key is made on first use and
    /// belongs to the device, not to a player.
    StudioDeviceProof studioDeviceProof(const std::string& challenge);
    /// The device key's thumbprint (RFC 7638).
    std::string studioDeviceId();
    /// The platform's proof that the player holds the game, for the studio's server to pass on; a new one each call. Throws `licence_proof_unavailable`.
    StudioLicenceProof studioLicenceProof();

    /// How far the server's clock is ahead of this device's, as the SDK last learned it; nothing before the first answer.
    std::optional<std::int64_t> serverOffsetMs() const;
    /// The app went to the background or came back.
    void setForeground(bool foreground);
    /// The network came back: the queues try at once (in the background).
    void online();
    /// One beat of the background work (heartbeats, sending every 30 s, the remote config every 5 min); the
    /// SDK's own thread calls it every second unless Options::backgroundLoop is off.
    void tick();
    /// Stops the SDK: the level in play ends as a quit, the session ends, what waits is written to the store.
    void shutdown();
    /// Cuts the network under a `shutdown` that is still going on when the host cannot wait for it any longer (the engine is quitting and the HTTP
    /// module goes away): what was not sent stays in the store for the next launch.
    void closeNetwork();

private:
    struct Impl;
    explicit Client(Options options);
    std::unique_ptr<Impl> impl_;
};
}  // namespace krtu
