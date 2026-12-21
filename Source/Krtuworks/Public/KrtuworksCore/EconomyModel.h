#pragma once

#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <vector>

#include "KrtuworksCore/Export.h"
#include "KrtuworksCore/Json.h"

namespace krtu
{
/// A purchase's status, as the server names it (a value this SDK does not know is passed on as it came).
namespace PurchaseStatus
{
constexpr const char* Starting = "STARTING";
/// A phone's purchase opened on the server and not yet paid in the store.
constexpr const char* AwaitingStore = "AWAITING_STORE";
constexpr const char* AwaitingApproval = "AWAITING_APPROVAL";
constexpr const char* Processing = "PROCESSING";
constexpr const char* Completed = "COMPLETED";
constexpr const char* Canceled = "CANCELED";
constexpr const char* Expired = "EXPIRED";
constexpr const char* Failed = "FAILED";
/// The order was not completed. Show the player the support link (Purchase::supportUrl).
constexpr const char* NotCompleted = "NOT_COMPLETED";
constexpr const char* RefundInProgress = "REFUND_IN_PROGRESS";
constexpr const char* Refunded = "REFUNDED";
/// A PurchaseResult only: the result is not known yet; read it later with Client::purchases().
constexpr const char* Pending = "PENDING";
}  // namespace PurchaseStatus

struct KRTU_API EconomySlot
{
    /// The slot group the slot is in: a slot is named by its group and its number.
    std::string group = "default";
    /// The number the player sees (1-64) inside its group.
    int index = 0;
    /// Grows each time the slot is emptied; a fill names the version it read. Decimal text.
    std::string emptyVersion;
    /// `EMPTY`, `FILLED`, `IN_MATCH` (held by a match being settled) or `CLOSED` (past the capacity, emptied).
    std::string state;
    /// Currency can fill it now.
    bool fillable = false;
    std::optional<std::string> item;
    std::optional<std::string> instanceId;
    /// A fill of this slot was sent and its terminal answer is not known yet (the result is pending): show "result pending" instead of
    /// "failed" or an empty slot. It clears when the answer is known; a fill left pending for more than 10 minutes is dropped.
    bool pendingFill = false;
};

struct KRTU_API EconomyWallet
{
    std::string currency;
    /// Decimal text: show it as it is and never do arithmetic on it as a number. It may be negative (a debt, e.g. after a refund of a purchase that granted currency).
    std::string balance;
};

/// How many of one consumable item the player holds.
struct KRTU_API ItemStack
{
    std::string item;
    std::int64_t count = 0;
};

struct KRTU_API EconomySeason
{
    std::string key;
    /// The season's name in the SDK's language (the English one where there is no translation).
    std::string name;
    /// An opaque key the game maps to its look; nothing for none.
    std::optional<std::string> theme;
    std::string startsAt;
    std::string endsAt;
    bool salesOpen = false;
};

struct KRTU_API OwnedItem
{
    std::string item;
    std::optional<std::string> scope;
};

struct KRTU_API PendingAbility
{
    std::string instanceId;
    std::string item;
};

/// One slot group of the player: its capacity and every slot of it.
struct KRTU_API EconomySlotGroup
{
    std::string key;
    std::string name;
    int capacity = 0;
    std::vector<EconomySlot> slots;
};

struct KRTU_API EconomyInventory
{
    /// False: new spending is off; what is owned, the slots and the balances still show.
    bool enabled = false;
    /// The capacity of the `default` slot group.
    int capacity = 0;
    /// The slots of the `default` slot group; `slotGroups` has every group's.
    std::vector<EconomySlot> slots;
    /// Every slot group of the app with its capacity and the player's slots in it.
    std::vector<EconomySlotGroup> slotGroups;
    /// Slot items waiting for a free slot, oldest first.
    std::vector<PendingAbility> pending;
    std::vector<EconomyWallet> wallets;
    /// The consumable items held in counts (an app without slots); only items with a count above zero.
    std::vector<ItemStack> stacks;
    std::vector<OwnedItem> owned;
    /// The main track's running season: what `seasons["main"]` holds.
    std::optional<EconomySeason> season;
    /// The running season of every season track (nothing between two seasons of a track). `main` is always there.
    std::map<std::string, std::optional<EconomySeason>> seasons;
    /// The key of the running season of every track, nothing between two seasons.
    std::map<std::string, std::optional<std::string>> currentSeasons;
    bool purchaseBan = false;
    std::string serverTime;
    /// True for the copy kept on this device: for showing only, never for deciding what the player may do.
    bool stale = false;
};

struct KRTU_API CatalogPrice
{
    std::string currency;
    /// Show it with `currencyDecimals` decimals, never with the engine's own currency table.
    std::int64_t amountMinor = 0;
    int currencyDecimals = 0;
    /// `COUNTRY` or `CURRENCY_BASE`.
    std::string source;
};

/// What an item line gives instead of the item when the player already holds it for good.
struct KRTU_API CatalogInstead
{
    std::string currency;
    std::int64_t amount = 0;
    /// The currency's name.
    std::string name;
};

struct KRTU_API CatalogContent
{
    std::string item;
    std::string name;
    /// `DURABLE`, `INSTANCE` or `CURRENCY`.
    std::string kind;
    int qty = 0;
    /// A currency line (`kind` `CURRENCY`): the currency it gives (`item` is then empty) and the amount; nothing on an item line.
    std::optional<std::string> currency;
    std::optional<std::int64_t> amount;
    /// An item line: what the player gets instead of the item when they already hold it for good; nothing for none.
    std::optional<CatalogInstead> ifOwned;
};

struct KRTU_API CatalogProduct
{
    std::string key;
    std::string name;
    /// What the store sells it as: CONSUMABLE, NON_CONSUMABLE, DLC (one-time, permanent) or SUBSCRIPTION (its contents again every period).
    std::string type = "NON_CONSUMABLE";
    /// A subscription's billing period (P1M, P1Y, ...); nothing on any other product.
    std::optional<std::string> period;
    /// A subscription product: the player's subscription state (ACTIVE, CANCELED, TRIAL_NO_ACCESS, GRACE, BILLING_RETRY, EXPIRED; ACTIVE and CANCELED have access; TRIAL_NO_ACCESS is a store free trial whose product gives nothing during the trial, with no access and no end of access); nothing when they never had one.
    std::optional<std::string> subscriptionState;
    /// The end of the paid period in force while there is access (ISO time), else nothing.
    std::optional<std::string> subscriptionAccessUntil;
    /// Whether the subscription renews at the end of the paid period (false once canceled, or when the store does not say).
    bool subscriptionAutoRenew = false;
    bool seasonBound = false;
    /// The season track a season-bound product sells on (`main` unless the studio put it on another); nothing when it is not season-bound.
    std::optional<std::string> seasonTrack;
    std::vector<CatalogContent> contents;
    std::optional<std::string> offerId;
    std::optional<CatalogPrice> price;
    bool available = false;
    /// Why the product cannot be bought now (nothing when it can), e.g. `platform_not_supported`, `already_owned`.
    std::optional<std::string> unavailable;
    /// The product's id in the platform's store; nothing where no store sells it. Its price is the store's own
    /// (`price` is empty): read it with Client::storeProducts().
    std::optional<std::string> storeProductId;
    /// The server's `storeExtras` of the product: the store's own words (an offer the product is sold with), which only the store's bridge reads;
    /// the core hands them over unchanged. Nothing when there are none.
    std::optional<Json> storeExtras;
};

struct KRTU_API TokenPrice
{
    std::string currency;
    std::int64_t amount = 0;
};

struct KRTU_API CatalogItem
{
    std::string key;
    std::string name;
    std::string kind;
    /// What currency buys it for; nothing when currency does not buy it.
    std::optional<TokenPrice> price;
};

struct KRTU_API EconomyCatalog
{
    std::vector<CatalogProduct> products;
    std::vector<CatalogItem> items;
    std::string serverTime;
};

struct KRTU_API PurchaseGrant
{
    /// The item given; empty on a currency entry.
    std::string item;
    std::optional<std::string> scope;
    std::vector<std::string> instanceIds;
    /// How many of the item, when the server says.
    std::optional<int> qty;
    /// A currency entry: the currency given and the amount; nothing on an item entry.
    std::optional<std::string> currency;
    std::optional<std::int64_t> amount;
    /// A currency entry paid in place of an item (the player already held it for good): that item's key; nothing otherwise.
    std::optional<std::string> insteadOf;
};

/// A store purchase's store side: what the SDK buys through the store.
struct KRTU_API PurchaseStore
{
    std::string store;
    std::string productId;
    std::string accountToken;
    /// The `extras` of the order's `store` object: the store's own words (an offer, a plan to replace) the store's bridge reads. The core reads
    /// none of it; nothing when there are none.
    std::optional<Json> extras;
};

/// The same card sold twice (a race between stores): the server keeps one grant. `action` is `REQUEST_REFUND` (the player
/// can ask the store for the money back: Client::beginStoreRefundRequest), `WAITING`, `REFUNDING` or `DECLINED`.
struct KRTU_API PurchaseDuplicate
{
    std::string action;
    std::optional<std::string> transactionId;
};

struct KRTU_API Purchase
{
    std::string id;
    std::string requestId;
    std::string steamOrderId;
    /// One of PurchaseStatus, or a newer value this SDK does not know.
    std::string status;
    std::string product;
    std::string name;
    std::string currency;
    std::int64_t amountMinor = 0;
    int currencyDecimals = 0;
    std::string createdAt;
    /// Why an ordinary failure failed; nothing otherwise.
    std::optional<std::string> failure;
    /// `NOT_COMPLETED` only: the order was not completed, show the player this support link.
    std::optional<std::string> supportUrl;
    std::optional<std::vector<PurchaseGrant>> granted;
    /// A phone purchase only.
    std::optional<PurchaseStore> store;
    std::optional<PurchaseDuplicate> duplicate;
};

struct KRTU_API SlotFillResult
{
    EconomySlot slot;
    std::optional<EconomyWallet> wallet;
    std::string instanceId;
    /// True: this slot version was filled before; nothing was charged now.
    bool replayed = false;
};

/// What Client::buyItem answers: the item bought, the wallet that paid and the count held afterwards.
struct KRTU_API ItemBuyResult
{
    std::string item;
    int qty = 0;
    std::optional<EconomyWallet> wallet;
    /// How many of the item the player holds now.
    std::int64_t count = 0;
    /// True: this request id was bought before; nothing was charged now.
    bool replayed = false;
};

/// What Client::consume answers: how many were used up and the count left.
struct KRTU_API ItemConsumeResult
{
    std::string item;
    int consumed = 0;
    std::int64_t count = 0;
    /// True: this request id consumed before; nothing was taken now.
    bool replayed = false;
};

/// How Client::purchase ended.
struct KRTU_API PurchaseResult
{
    /// A final status (COMPLETED, CANCELED, EXPIRED, FAILED, NOT_COMPLETED, REFUNDED, REFUND_IN_PROGRESS) or PENDING: not known yet.
    std::string outcome;
    /// The purchase as last read; nothing when no answer named it.
    std::optional<Purchase> purchase;
};

/// The economy values as JSON in the server's shape (balances as decimal text), for the engine's generic calls.
KRTU_API Json toJson(const EconomyInventory& inventory);

KRTU_API Json toJson(const EconomyCatalog& catalog);

KRTU_API Json toJson(const Purchase& purchase);

KRTU_API Json toJson(const PurchaseResult& result);

KRTU_API Json toJson(const SlotFillResult& result);

KRTU_API Json toJson(const ItemBuyResult& result);

KRTU_API Json toJson(const ItemConsumeResult& result);
}  // namespace krtu
