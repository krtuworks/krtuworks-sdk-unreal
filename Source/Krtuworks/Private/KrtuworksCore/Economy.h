#pragma once

#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "Api.h"
#include "OwnerData.h"
#include "EconomyCalls.h"
#include "EconomyChanges.h"
#include "EconomyCopy.h"
#include "EconomyFillStore.h"
#include "EconomyFlights.h"
#include "EconomyItems.h"
#include "EconomyKeys.h"
#include "EconomyOrdered.h"
#include "EconomyParse.h"
#include "EconomyPurchases.h"
#include "EconomyReads.h"
#include "EconomyRecords.h"
#include "EconomyRecovery.h"
#include "EconomySlots.h"

namespace krtu::detail
{
/// The player's economy in this app and environment (krtuworks-sdk-js/src/economy.ts has the reads and the fill, the Unity
/// package's Economy.cs the same purchase flow): the inventory, the catalog, the purchases, the currency fill of a slot, and on
/// Steam the real-money purchase with the overlay's approval. Every call is synchronous and made from the SDK's threads.
///
/// This class builds the parts, wires them and passes the calls on; each part owns its state.
/// Mutexes (all leaves: nothing is called while one is held; the part named guards the state named):
///   EconomyChanges   the handler the app gave
///   EconomySlots     the fills running now (a running fill's own mutex is taken after it is released)
///   EconomyRecords   one change of the purchase records at a time
///   EconomyPurchases the players whose purchase flow runs
/// Named lock (`EconomyKeys::lock`, per player, across clients on one store): it guards the kept copy, its answer number, its resync
/// mark, the requests in flight and the stored fills. It is held only by the part functions that say so, never while a request is sent,
/// and never while another named lock is taken; the handler is told after it is released.
class Economy : public OwnerData
{
public:
    /// The economy has no records before the first player. A merged account's records stay as they are: the merge is the server's, and the
    /// inventory is read again for the player who plays.
    void adoptAnonymous(const std::string&) override {}
    void merged(const std::string&, const std::string&) override {}
    void deleted(const std::string& owner) override;

    /// The open session's id; with true, a session is opened first when none is and sessions are wanted.
    using SessionId = std::function<std::optional<std::string>(bool open)>;

    Economy(const Resolved& opts, Api& api, KeyValueStore& store, Identity& identity, SessionId sessionId,
        std::function<bool(const std::string& module)> moduleOn, PlatformPurchases* platform, const CancelToken& stop);

    /// Called with the inventory (and the player it is for) each time a server answer replaced the copy kept on this device.
    void setChangedHandler(std::function<void(const std::string& owner, const EconomyInventory&)> handler);

    EconomyInventory inventory();
    std::optional<EconomyInventory> keptInventory();
    EconomyCatalog catalog();
    Purchase purchaseById(const std::string& id);
    std::vector<Purchase> purchases(int limit);
    SlotFillResult fillSlot(int index, const std::string& itemKey, const std::string& group = "default");
    ItemBuyResult buyItem(const std::string& itemKey, std::optional<int> qty);
    ItemConsumeResult consume(const std::string& itemKey, int qty);
    std::vector<OrderedOrder> orderedOrders();
    OrderedChange chooseOrdered(const std::string& id, const std::string& choice);
    OrderedChange setOrderedRefundConsent(const std::string& id, bool consent);
    OrderedOrder reportOrderedRefundPage(const std::string& id, const std::string& event);

    Purchase startPurchase(const std::string& productKey, const std::string& offerId, const std::string& requestId, const std::optional<std::string>& language);
    Purchase sendAuthorization(const std::string& purchaseId, const std::string& steamOrderId, bool authorized);
    Purchase syncPurchase(const std::string& purchaseId);
    Purchase cancelPurchase(const std::string& purchaseId);
    PurchaseResult purchase(const std::string& productKey, const std::string& offerId, const std::optional<std::string>& language);

    /// At a Steam player's arrival: the unfinished purchases this device started are found and settled.
    void recover();

    static constexpr auto searchWaitsMs = EconomyRecovery::searchWaitsMs;
    static constexpr std::int64_t emptyForMs = EconomyRecovery::emptyForMs;
    static constexpr std::size_t recordsKept = EconomyRecords::kept;
    static constexpr auto fillRetryWaitsMs = EconomySlots::retryWaitsMs;
    static constexpr std::size_t fillSendAttempts = EconomySlots::sendAttempts;
    static constexpr auto tradeRetryWaitsMs = EconomyItems::retryWaitsMs;

private:
    KeyValueStore& store_;
    EconomyKeys keys_;
    EconomyCalls calls_;
    EconomyCopy copy_;
    EconomyFlights flights_;
    EconomyFillStore fills_;
    EconomyChanges changes_;
    EconomyReads reads_;
    EconomySlots slots_;
    EconomyItems items_;
    EconomyOrdered ordered_;
    EconomyRecords records_;
    EconomyPurchases purchases_;
    EconomyRecovery recovery_;
};
}  // namespace krtu::detail
