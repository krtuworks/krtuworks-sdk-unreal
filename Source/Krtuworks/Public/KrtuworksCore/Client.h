#pragma once

#include "KrtuworksCore/Export.h"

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
    /// Waits for the work that follows a player's arrival (tests, or a game that wants to know it is done).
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
    LeaderboardPage getLeaderboardEntries(const std::string& key, const std::string& scope = "global", int limit = 25, int offset = 0);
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

    /// `GET /v1/me/economy`: the player's slots, waiting abilities, wallets (balances as decimal text: show them as they are,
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
    /// Buys an ability with tokens into the empty slot `index` (the number the player sees), for the slot version the last
    /// inventory read showed (read first when this player has none kept). A slot version is filled once: a repeat of a
    /// fill whose answer was lost is answered `replayed` and charged nothing. `slot_version_stale` reads the inventory
    /// again before it is thrown. std::invalid_argument for a slot the inventory does not have.
    SlotFillResult fillSlot(int index, const std::string& itemKey);
    /// Blocks until this launch's settling of unfinished purchases has run (tests and tools; a game does not need it).
    void waitPurchaseRecovery();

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

private:
    struct Impl;
    explicit Client(Options options);
    std::unique_ptr<Impl> impl_;
};
}  // namespace krtu
