#pragma once

#include "KrtuworksCore/Export.h"

#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "KrtuworksCore/Json.h"

// The platform seams: what a platform's own store, ad networks and game identity give the SDK. The core is plain C++ and knows
// none of their SDKs or names; a module implements these three interfaces over a store, an ad network or a game identity and
// hands them to Options. Every method is called from the SDK's own threads and may block; an implementation that needs the UI
// thread hops to it itself.

namespace krtu
{
namespace detail
{
class MobileStore;
}

// ── Store ───────────────────────────────────────────────────────────────

/// A store transaction as the store hands it over. `store` names the store; `wire` is the store's own proof of the payment in the shape the
/// server takes it (its `proof` member), built by the store's bridge from what the store gave.
struct KRTU_API StoreProof
{
    std::string store;
    std::string transactionId;
    std::string productId;
    Json wire;
};

/// One stretch of the price a subscription offer charges, in the order the store applies them: a free trial, an introductory price, the
/// recurring price. The text is the store's, in the player's currency.
struct KRTU_API StorePricePhase
{
    std::string localizedPrice;
    std::optional<std::string> currency;
    std::int64_t priceMicros = 0;
    /// The length of one billing period, ISO 8601 (`P7D`, `P1W`, `P1M`, `P1Y`).
    std::string period;
    /// How many billing periods the phase lasts; 0 when it repeats until the player cancels.
    int cycles = 1;
    bool repeatsUntilCancelled = false;
};

/// A product as the store shows it: the price is the store's, in the player's currency. For a subscription `localizedPrice`,
/// `currency` and `priceMicros` are the recurring price and `phases` the whole offer the purchase will check out with (its last
/// phase is the recurring price); `phases` stays empty for a one-time product, and on the App Store holds the introductory offer
/// only where the player is eligible for it.
struct KRTU_API StoreProduct
{
    std::string id;
    std::string title;
    std::string localizedPrice;
    std::optional<std::string> currency;
    std::optional<std::int64_t> priceMicros;
    std::vector<StorePricePhase> phases;
};

/// A product from a native store bridge's answer: `{id, title, localizedPrice, currency?, priceMicros?, phases?}`, each phase
/// `{localizedPrice, currency?, priceMicros, period, cycles, repeats}`. A phase the bridge spelled incompletely drops the whole list
/// (a partial list would read as a different offer).
KRTU_API StoreProduct storeProductOf(const Json& wire);

/// A product the store is asked about: its store id, whether the catalog sells it as a subscription (false when only an order names it),
/// and `extras`, the server's own words about the product for this store (an offer to buy it with, a plan to replace). The core never
/// reads them: the store's bridge does.
struct KRTU_API StoreSku
{
    std::string id;
    bool subscription = false;
    std::optional<Json> extras;
};

/// How the store's refund request sheet ended.
enum class StoreRefundStatus
{
    /// The player sent the request to the store.
    Success,
    /// The player closed the sheet without sending it.
    Cancelled,
};

enum class StorePurchaseKind
{
    /// The store took the payment: `proof` is set.
    Purchased,
    /// Waiting for someone else's approval (a parent, a slow payment method); the transaction arrives later through listUnfinished.
    Pending,
    /// The player closed the store's sheet.
    Cancelled,
    /// The store could not complete it.
    Failed,
};

struct KRTU_API StorePurchase
{
    StorePurchaseKind kind = StorePurchaseKind::Failed;
    std::optional<StoreProof> proof;
    /// For Failed: what the store said (log text, never shown to the player as is), or, when `code` is set, plain words for the player.
    std::string reason;
    /// For Failed: set when the bridge refused the purchase for a reason the game can act on (`subscription_other_account`: the subscription to replace was bought with another store account; `subscription_other_player`: it belongs to another account of the game on this store account; `subscription_not_known_yet`: it may be this account's but the server has not read it yet, try again shortly); the purchase then ends with an Error of this code and `reason` as its message.
    std::optional<std::string> code;
};

/// What the server wrote when it granted a purchase. Only the SDK makes one, and only from the server's answer, so a bridge
/// cannot finish a transaction the server did not grant: IMobileStoreBridge::finish asks for it. `grantId()` is empty when the
/// server settled the transaction for good without granting it (an App Store transaction it will never grant).
class KRTU_API ServerGrantReceipt
{
public:
    const std::string& grantId() const { return grantId_; }

private:
    friend class detail::MobileStore;
    explicit ServerGrantReceipt(std::string grantId) : grantId_(std::move(grantId)) {}
    std::string grantId_;
};

/// The platform's store. The SDK buys through it, sends the transaction to the server and calls finish() ONLY with the server's
/// receipt: a transaction the store still shows as unfinished is the proof the server has not granted it yet, and is sent
/// again at the next launch (the server answers the same receipt). An implementation must keep a purchased transaction
/// unfinished until finish() (StoreKit 2: do not call Transaction.finish; Play Billing: do not acknowledge or consume: the
/// server acknowledges a Google purchase itself).
class KRTU_API IMobileStoreBridge
{
public:
    virtual ~IMobileStoreBridge() = default;
    /// The store's country (`USA`), or empty when it does not tell.
    virtual std::string storefront() = 0;
    /// The products of `skus` the store knows, with the store's own prices.
    virtual std::vector<StoreProduct> listProducts(const std::vector<StoreSku>& skus) = 0;
    /// How the store's transactions end: true when the app finishes them (StoreKit: Transaction.finish, which the SDK asks for with the
    /// server's receipt or its say-so that the outcome is recorded), false when the server settles them (Play: the server acknowledges the
    /// purchase, and the app's finish() has nothing to do).
    virtual bool appFinishes() = 0;
    /// Opens the store's purchase for `sku`. The bridge reads the store's own extras of the sku and refuses (a Failed result, nothing opened)
    /// what it cannot do exactly as named: it never buys something other than what the server named. `accountToken` is the server's per-order
    /// token (StoreKit's appAccountToken, a UUID, or Play Billing's obfuscatedAccountId: the same text).
    virtual StorePurchase purchase(const StoreSku& sku, const std::string& accountToken) = 0;
    /// The transactions the store paid and the app has not finished.
    virtual std::vector<StoreProof> listUnfinished() = 0;
    /// Every transaction the store knows for this player, finished or not (StoreKit's Transaction.all; Google: the purchases
    /// the player owns), for restoring on a new device. Empty by default: unfinished ones come from listUnfinished.
    virtual std::vector<StoreProof> listHistory() { return {}; }
    /// The server granted `proof`: finish the store transaction.
    virtual void finish(const StoreProof& proof, const ServerGrantReceipt& receipt) = 0;
    /// Opens the store's own refund request for the transaction (StoreKit's beginRefundRequest). Only on the player's action.
    /// `Cancelled` when the player closed the sheet without asking; a sheet that could not open throws.
    virtual StoreRefundStatus beginRefundRequest(const std::string& transactionId) = 0;
};

/// One transaction's answer to a restore: `result` is GRANTED, ALREADY, PENDING, REVIEW or REJECTED.
struct KRTU_API StoreRestoreEntry
{
    int index = 0;
    std::string result;
    std::optional<std::string> purchaseId;
    std::optional<std::string> reason;
};

// ── Ads ─────────────────────────────────────────────────────────────────

/// The ad network's consent (the user messaging platform) state.
enum class AdConsent
{
    /// Not read yet.
    Unknown,
    /// Ads need the player's answer first.
    Required,
    /// The player answered; ads may be requested.
    Obtained,
    /// The player's region needs no answer.
    NotRequired,
};

enum class AdShowKind
{
    Shown,
    Failed,
};

struct KRTU_API AdShow
{
    AdShowKind kind = AdShowKind::Failed;
    /// For Failed: what the ad network said (log text).
    std::string reason;
};

class IAdsFormatsBridge;

/// One ad network's bridge. A placement is shown through the bridge whose network() is the placement's; the consent of the network belongs to
/// its bridge. An ad that cannot be shown is a result (Failed), never an exception.
class KRTU_API IAdsBridge
{
public:
    virtual ~IAdsBridge() = default;
    /// The network this bridge shows ads of, as the server names it on a placement (`ADMOB`).
    virtual std::string network() = 0;
    /// This bridge as an IAdsFormatsBridge (the SDK is built without RTTI); nothing for a bridge that serves full-screen and rewarded ads only.
    virtual IAdsFormatsBridge* asFormats() { return nullptr; }
    virtual AdConsent consent() = 0;
    /// Refreshes the consent information from the network (always, even when the player answered before) and shows the consent
    /// form only when the refreshed information says the player has to answer; gives the state afterwards.
    virtual AdConsent requestConsent() = 0;
    /// Whether the network's consent rules require the game to offer a privacy options entry (the refreshed information says so).
    virtual bool privacyOptionsRequired() = 0;
    /// Shows the network's privacy options form, where the player changes the consent answer. True when the form was shown.
    virtual bool showPrivacyOptions() = 0;
    /// Shows a full-screen ad and returns when it is closed (or could not be shown). `adUnit` is the ad unit the server named for the
    /// session's platform; nothing when it named none, and the bridge then falls back to the unit of its own settings for the placement.
    /// `nonPersonalized` is true when the server allows only ads that are not personalized for this player: the request must ask the
    /// network for them.
    virtual AdShow showInterstitial(const std::string& placement, const std::optional<std::string>& adUnit, bool nonPersonalized) = 0;
    /// Shows a rewarded ad. `adUnit` is the ad unit the server's ticket names (the unit its verified callback must match); nothing only when
    /// the ticket named none, and the bridge then falls back to the unit of its own settings for the placement. `customData` and `userId`
    /// go to the network's server-side verification options unchanged; `nonPersonalized` is as for `showInterstitial`.
    virtual AdShow showRewarded(const std::string& placement, const std::optional<std::string>& adUnit, const std::string& customData, const std::string& userId, bool nonPersonalized) = 0;
};

/// Where a banner sits on the screen.
enum class BannerPosition
{
    Top,
    Bottom,
};

/// Why the app asks for an app-open ad: the process just started, or the app came back to the foreground.
enum class AppOpenTrigger
{
    ColdStart,
    Foreground,
};

/// What the bridges can show: one ad network and the formats (`FULLSCREEN`, `REWARDED`, `APP_OPEN`, `BANNER`) its native handler serves.
struct KRTU_API AdCapability
{
    std::string network;
    std::vector<std::string> formats;
};

/// A network's bridge for the app-open and banner formats, next to IAdsBridge. A bridge that is only an IAdsBridge shows full-screen and
/// rewarded ads; a placement of any other format is treated as no fill (never an error).
class KRTU_API IAdsFormatsBridge : public IAdsBridge
{
public:
    IAdsFormatsBridge* asFormats() override { return this; }
    /// The formats this bridge serves.
    virtual std::vector<std::string> formats() = 0;
    /// Shows an app-open ad and returns when it is closed (or could not be shown). `adUnit` is the unit the server named; nothing: the bridge's settings unit for the placement.
    virtual AdShow showAppOpen(const std::string& placement, const std::optional<std::string>& adUnit, bool nonPersonalized) = 0;
    /// Creates the placement's banner (an anchored adaptive banner as wide as the screen) and shows it; a banner of the placement shown already is replaced.
    virtual AdShow showBanner(const std::string& placement, const std::optional<std::string>& adUnit, BannerPosition position, bool nonPersonalized) = 0;
    /// Hides the placement's banner without destroying it; false when it has none.
    virtual bool hideBanner(const std::string& placement) = 0;
    /// Removes the placement's banner; false when it has none.
    virtual bool destroyBanner(const std::string& placement) = 0;
    /// Lays every banner out again for the screen size now (a rotation, a window resize).
    virtual void relayoutBanners() = 0;
    /// The impressions the network counted for the placement's banner since the last call, then forgotten.
    virtual int takeBannerImpressions(const std::string& placement) = 0;
};

// ── Game identity ───────────────────────────────────────────────────────

/// A game identity's proof of who is playing: `provider` names the identity service (`GAME_CENTER`, `PLAY_GAMES`), `key` the name a session
/// open wraps it under (`platformProof` is `{<key>: <proof>}`) and `proof` is the proof object itself (the `proof` of a sign-in grant).
struct KRTU_API PlatformIdentityProof
{
    std::string provider;
    std::string key;
    Json proof;

    /// The proof as a session open sends it.
    Json forSession() const { return Json::object({{key, proof}}); }
};

/// The platform's game identity. The proof is made fresh at each session open and is single use at the server.
class KRTU_API IPlatformIdentityBridge
{
public:
    virtual ~IPlatformIdentityBridge() = default;
    /// A fresh proof, or nothing when the player is not signed in to the game service (the session then opens without one). A service that
    /// signs the player in as the app starts may be waited for a little; `cancel` ends the wait when the client shuts down. Called on the
    /// SDK's own threads, never the game thread.
    virtual std::optional<PlatformIdentityProof> getProof(const CancelToken& cancel) = 0;
};

// ── Device proof ────────────────────────────────────────────────────────

/// The platform's attestation that the game is a genuine copy on a genuine device (App Attest, Play Integrity), for the studio's server to
/// pass on. The SDK asks the server for a one-time challenge and the bridge binds its proof to it; a platform whose proof uses a device key
/// keeps that key itself. Called on the SDK's own threads, never the game thread.
class KRTU_API IDeviceProofBridge
{
public:
    virtual ~IDeviceProofBridge() = default;
    /// The device key this install's proofs are made with, or nothing when the platform uses none or none is made yet.
    virtual std::optional<std::string> keyId(const CancelToken& cancel) = 0;
    /// The platform's proof members bound to `challenge`. `keyKnown` is the server's word on keyId()'s key (nothing when no key was named):
    /// false means the bridge makes and registers a new key with this proof. Throws krtu::Error when the platform gives no proof.
    virtual Json prove(const std::string& challenge, std::optional<bool> keyKnown, const CancelToken& cancel) = 0;
};

// ── Ads: what the server says ───────────────────────────────────────────

/// Which ads the server allows this player: by age, none under 13 or when the age is unknown, ads that are not personalized for 13 to 17.
enum class AdMode
{
    /// No ad is shown. Also what a missing or unknown server value reads as.
    Off,
    NonPersonalized,
    Standard,
};

/// What a rewarded placement gives: an amount of a currency, or a count of an item.
struct KRTU_API AdReward
{
    /// Set for a currency reward.
    std::optional<std::string> currency;
    std::int64_t amount = 0;
    /// Set for an item reward.
    std::optional<std::string> item;
    int qty = 0;
};

/// One placement of the app as this session may be shown it.
struct KRTU_API AdPlacementStatus
{
    std::string placement;
    /// `FULLSCREEN` (shown at a moment the game reports), `REWARDED` (shown when the player asks), `APP_OPEN` (shown when the app opens) or `BANNER` (a strip of the screen). A value this SDK does not know is passed on as it came.
    std::string type;
    /// The ad network that shows the placement (`ADMOB`); empty when the server named none, which no bridge serves.
    std::string network;
    /// The ad unit of this session's platform; nothing when the placement has none.
    std::optional<std::string> unit;
    /// An `APP_OPEN` placement: the least hours between two of its ads.
    std::optional<int> intervalHours;
    /// True when the capabilities this build reported do not include the placement's network and format.
    bool unsupported = false;
    /// The same decision a moment or a ticket asks: false means an ad asked for now is refused.
    bool available = false;
    /// Rewarded placements: `FIXED` (the player asks, the reward is fixed) or `BOOST` (the app's server announces a reward the player may increase).
    std::optional<std::string> rewardKind;
    /// A `FIXED` placement's reward.
    std::optional<AdReward> reward;
    /// A limited `FIXED` placement: the rewards left today; nothing when it has no daily limit.
    std::optional<int> remainingToday;
};

/// A boost the app's server announced and the player has not started yet: Client::showBoostAd starts it.
struct KRTU_API AdOffer
{
    std::string ticketId;
    /// The server's operation id the boost belongs to (for a match boost `match:<id>:seat:<n>`); empty when the server sent none.
    std::string ref;
    std::string placement;
    std::string kind;
    /// The extra reward the ad gives.
    AdReward reward;
    /// The ad must be started before this time (ISO).
    std::string startBy;
};

enum class AdTicketState
{
    /// A state this SDK version does not know.
    Unknown,
    /// Issued and claimed; the ad is being shown or its confirmation has not reached the server yet.
    Claimed,
    /// The reward was paid.
    Paid,
    /// The reward will not be paid.
    Forfeit,
    /// Issued and not claimed yet.
    Issued,
};

/// `GET /v1/me/ads/rewarded/{ticketId}`: where a rewarded ad's ticket stands, read from the server (a balance change is not evidence of this ticket's payment).
struct KRTU_API AdTicket
{
    std::string ticketId;
    std::string placement;
    std::string kind;
    AdTicketState state = AdTicketState::Unknown;
    /// What the ticket pays.
    AdReward reward;
    /// The server's operation id of the ticket; nothing when the server sent none.
    std::optional<std::string> ref;
    /// The ad must be started before this time (ISO).
    std::string startBy;
    /// When the reward was paid (ISO); nothing until it is.
    std::optional<std::string> paidAt;
};

/// `GET /v1/me/ads`: whether this player sees ads, what exempts them, the placements and the boost offers.
struct KRTU_API AdsStatus
{
    bool enabled = false;
    bool platformEligible = false;
    AdMode mode = AdMode::Off;
    bool adFree = false;
    bool seasonPass = false;
    std::vector<AdPlacementStatus> placements;
    std::vector<AdOffer> offers;
    std::string serverTime;
};

enum class AdOutcome
{
    Shown,
    /// The right was taken and the ad could not be shown; it is not given back.
    Failed,
    /// Nothing was shown and no right was taken (not due, not available, taken elsewhere, exempt, no consent, no bridge, no answer).
    Unavailable,
};

struct KRTU_API AdResult
{
    AdOutcome outcome = AdOutcome::Unavailable;
    /// Why it is not Shown (a server code like `ad_already_shown` or `daily_cap_reached`, or `consent`, `no_bridge`, `no_answer`, `no_show`).
    std::string reason;
    /// A rewarded ad: the ticket the ad was claimed with (the reward is paid when the ad network confirms the ad to the server); nothing otherwise.
    std::optional<std::string> ticketId;
    /// A rewarded ad: the server's operation id of the ticket (the same value as AdOffer::ref); nothing when the server sent none.
    std::optional<std::string> ref;
    /// A rewarded ad: what the ticket pays.
    std::optional<AdReward> reward;
};
}  // namespace krtu
