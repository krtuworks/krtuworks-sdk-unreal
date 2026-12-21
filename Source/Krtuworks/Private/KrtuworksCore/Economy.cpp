#include "Economy.h"

namespace krtu::detail
{
Economy::Economy(const Resolved& opts, Api& api, KeyValueStore& store, Identity& identity, SessionId sessionId,
    std::function<bool(const std::string& module)> moduleOn, PlatformPurchases* platform, const CancelToken& stop)
    : store_(store),
      keys_(opts.clientId, store),
      calls_(api, identity),
      copy_(store, keys_, opts),
      flights_(store, keys_, opts),
      fills_(store, keys_, copy_, opts),
      changes_(keys_, copy_, fills_, calls_),
      reads_(opts, keys_, calls_, copy_, flights_, fills_, changes_, sessionId, [this](const std::string& owner) { slots_.beforeRead(owner); }),
      slots_(opts, stop, calls_, copy_, flights_, fills_, changes_, [this] { return reads_.inventory(); }),
      items_(opts, stop, calls_, copy_, flights_, [this] { return reads_.inventory(); }),
      ordered_(calls_),
      records_(store, keys_),
      purchases_(opts, stop, calls_, records_, std::move(sessionId), std::move(moduleOn), platform, [this] { return reads_.inventory(); }),
      recovery_(opts, stop, calls_, records_, purchases_)
{
}

void Economy::deleted(const std::string& owner)
{
    const auto lock = keys_.lock(owner);
    allOf({[&] { removeUnder(store_, keys_.of(owner)); }, [&] { removeUnder(store_, keys_.purchases(owner)); }});
}

void Economy::setChangedHandler(std::function<void(const std::string& owner, const EconomyInventory&)> handler)
{
    changes_.setHandler(std::move(handler));
}

EconomyInventory Economy::inventory()
{
    return reads_.inventory();
}

std::optional<EconomyInventory> Economy::keptInventory()
{
    return reads_.keptInventory();
}

EconomyCatalog Economy::catalog()
{
    return reads_.catalog();
}

Purchase Economy::purchaseById(const std::string& id)
{
    return purchases_.byId(id);
}

std::vector<Purchase> Economy::purchases(int limit)
{
    return purchases_.latest(limit);
}

SlotFillResult Economy::fillSlot(int index, const std::string& itemKey, const std::string& group)
{
    return slots_.fill(index, itemKey, group);
}

ItemBuyResult Economy::buyItem(const std::string& itemKey, std::optional<int> qty)
{
    return items_.buy(itemKey, qty);
}

ItemConsumeResult Economy::consume(const std::string& itemKey, int qty)
{
    return items_.consume(itemKey, qty);
}

std::vector<OrderedOrder> Economy::orderedOrders()
{
    return ordered_.list();
}

OrderedChange Economy::chooseOrdered(const std::string& id, const std::string& choice)
{
    return ordered_.choose(id, choice);
}

OrderedChange Economy::setOrderedRefundConsent(const std::string& id, bool consent)
{
    return ordered_.setRefundConsent(id, consent);
}

OrderedOrder Economy::reportOrderedRefundPage(const std::string& id, const std::string& event)
{
    return ordered_.reportRefundPage(id, event);
}

Purchase Economy::startPurchase(const std::string& productKey, const std::string& offerId, const std::string& requestId, const std::optional<std::string>& language)
{
    return purchases_.startFor(productKey, offerId, requestId, language);
}

Purchase Economy::sendAuthorization(const std::string& purchaseId, const std::string& steamOrderId, bool authorized)
{
    return purchases_.sendAuthorization(purchaseId, steamOrderId, authorized);
}

Purchase Economy::syncPurchase(const std::string& purchaseId)
{
    return purchases_.syncFor(purchaseId);
}

Purchase Economy::cancelPurchase(const std::string& purchaseId)
{
    return purchases_.cancelFor(purchaseId);
}

PurchaseResult Economy::purchase(const std::string& productKey, const std::string& offerId, const std::optional<std::string>& language)
{
    return purchases_.flowOf(productKey, offerId, language);
}

void Economy::recover()
{
    recovery_.recover();
}
}  // namespace krtu::detail
