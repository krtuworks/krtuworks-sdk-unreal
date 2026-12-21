#include "EconomyParse.h"

namespace krtu
{
namespace
{
Json slotJson(const EconomySlot& slot)
{
    return Json::object({{"group", slot.group}, {"index", slot.index}, {"emptyVersion", slot.emptyVersion}, {"state", slot.state}, {"fillable", slot.fillable},
        {"item", detail::eco::textJson(slot.item)}, {"instanceId", detail::eco::textJson(slot.instanceId)}, {"pendingFill", slot.pendingFill}});
}

Json grantedJson(const Purchase& purchase)
{
    if (!purchase.granted) return Json();
    Json out = Json::array();
    for (const auto& g : *purchase.granted)
    {
        Json ids = Json::array();
        for (const auto& id : g.instanceIds) ids.push(id);
        Json qty;
        if (g.qty) qty = Json(*g.qty);
        out.push(Json::object({{"item", g.item}, {"scope", detail::eco::textJson(g.scope)}, {"instanceIds", ids}, {"qty", qty},
            {"currency", detail::eco::textJson(g.currency)}, {"amount", detail::eco::wholeJson(g.amount)}, {"insteadOf", detail::eco::textJson(g.insteadOf)}}));
    }
    return out;
}

Json walletJson(const EconomyWallet& wallet)
{
    return Json::object({{"currency", wallet.currency}, {"balance", wallet.balance}});
}
}  // namespace

Json toJson(const EconomyInventory& inventory)
{
    Json slots = Json::array();
    for (const auto& slot : inventory.slots) slots.push(slotJson(slot));
    Json slotGroups = Json::array();
    for (const auto& group : inventory.slotGroups)
    {
        Json groupSlots = Json::array();
        for (const auto& slot : group.slots) groupSlots.push(slotJson(slot));
        slotGroups.push(Json::object({{"key", group.key}, {"name", group.name}, {"capacity", group.capacity}, {"slots", groupSlots}}));
    }
    Json pending = Json::array();
    for (const auto& p : inventory.pending) pending.push(Json::object({{"instanceId", p.instanceId}, {"item", p.item}}));
    Json wallets = Json::array();
    for (const auto& w : inventory.wallets) wallets.push(walletJson(w));
    Json stacks = Json::array();
    for (const auto& k : inventory.stacks) stacks.push(Json::object({{"item", k.item}, {"count", k.count}}));
    Json owned = Json::array();
    for (const auto& o : inventory.owned) owned.push(Json::object({{"item", o.item}, {"scope", detail::eco::textJson(o.scope)}}));
    Json season;
    if (inventory.season)
        season = Json::object({{"key", inventory.season->key}, {"name", inventory.season->name}, {"theme", detail::eco::textJson(inventory.season->theme)}, {"startsAt", inventory.season->startsAt}, {"endsAt", inventory.season->endsAt}, {"salesOpen", inventory.season->salesOpen}});
    Json seasons = Json::object();
    for (const auto& entry : inventory.seasons)
        seasons.members().push_back({entry.first, entry.second ? Json::object({{"key", entry.second->key}, {"name", entry.second->name}, {"theme", detail::eco::textJson(entry.second->theme)}, {"startsAt", entry.second->startsAt}, {"endsAt", entry.second->endsAt}, {"salesOpen", entry.second->salesOpen}}) : Json()});
    return Json::object({{"enabled", inventory.enabled}, {"capacity", inventory.capacity}, {"slots", slots}, {"slotGroups", slotGroups}, {"pending", pending}, {"wallets", wallets},
        {"stacks", stacks}, {"owned", owned}, {"season", season}, {"seasons", seasons}, {"purchaseBan", inventory.purchaseBan}, {"serverTime", inventory.serverTime}, {"stale", inventory.stale}});
}

Json toJson(const EconomyCatalog& catalog)
{
    Json products = Json::array();
    for (const auto& p : catalog.products)
    {
        Json contents = Json::array();
        for (const auto& c : p.contents) contents.push(Json::object({{"item", c.item}, {"name", c.name}, {"kind", c.kind}, {"qty", c.qty}, {"currency", detail::eco::textJson(c.currency)}, {"amount", detail::eco::wholeJson(c.amount)}, {"ifOwned", c.ifOwned ? Json::object({{"currency", c.ifOwned->currency}, {"amount", c.ifOwned->amount}, {"name", c.ifOwned->name}}) : Json()}}));
        Json price;
        if (p.price)
            price = Json::object({{"currency", p.price->currency}, {"amountMinor", p.price->amountMinor}, {"currencyDecimals", p.price->currencyDecimals}, {"source", p.price->source}});
        Json subscription = nullptr;
        if (p.subscriptionState) subscription = Json::object({{"state", *p.subscriptionState}, {"accessUntil", detail::eco::textJson(p.subscriptionAccessUntil)}, {"autoRenew", p.subscriptionAutoRenew}});
        products.push(Json::object({{"key", p.key}, {"name", p.name}, {"type", p.type}, {"period", detail::eco::textJson(p.period)}, {"subscription", subscription}, {"seasonBound", p.seasonBound}, {"seasonTrack", detail::eco::textJson(p.seasonTrack)}, {"contents", contents}, {"offerId", detail::eco::textJson(p.offerId)},
            {"price", price}, {"available", p.available}, {"unavailable", detail::eco::textJson(p.unavailable)},
            {"store", p.storeProductId ? Json::object({{"productId", *p.storeProductId}}) : Json()}}));
    }
    Json items = Json::array();
    for (const auto& i : catalog.items)
    {
        Json price;
        if (i.price) price = Json::object({{"currency", i.price->currency}, {"amount", i.price->amount}});
        items.push(Json::object({{"key", i.key}, {"name", i.name}, {"kind", i.kind}, {"price", price}}));
    }
    return Json::object({{"products", products}, {"items", items}, {"serverTime", catalog.serverTime}});
}

Json toJson(const Purchase& purchase)
{
    return Json::object({{"id", purchase.id}, {"requestId", purchase.requestId}, {"steamOrderId", purchase.steamOrderId}, {"status", purchase.status},
        {"product", purchase.product}, {"name", purchase.name}, {"currency", purchase.currency}, {"amountMinor", purchase.amountMinor},
        {"currencyDecimals", purchase.currencyDecimals}, {"createdAt", purchase.createdAt}, {"failure", detail::eco::textJson(purchase.failure)},
        {"supportUrl", detail::eco::textJson(purchase.supportUrl)}, {"granted", grantedJson(purchase)},
        {"store", purchase.store ? Json::object({{"store", purchase.store->store}, {"productId", purchase.store->productId}, {"accountToken", purchase.store->accountToken}}) : Json()},
        {"duplicate", purchase.duplicate ? Json::object({{"action", purchase.duplicate->action}, {"transactionId", detail::eco::textJson(purchase.duplicate->transactionId)}}) : Json()}});
}

Json toJson(const PurchaseResult& result)
{
    return Json::object({{"outcome", result.outcome}, {"purchase", result.purchase ? toJson(*result.purchase) : Json()}});
}

Json toJson(const SlotFillResult& result)
{
    return Json::object({{"slot", slotJson(result.slot)}, {"group", result.slot.group}, {"wallet", result.wallet ? walletJson(*result.wallet) : Json()}, {"instanceId", result.instanceId},
        {"replayed", result.replayed}});
}

Json toJson(const ItemBuyResult& result)
{
    return Json::object({{"item", result.item}, {"qty", result.qty}, {"wallet", result.wallet ? walletJson(*result.wallet) : Json()}, {"count", result.count},
        {"replayed", result.replayed}});
}

Json toJson(const ItemConsumeResult& result)
{
    return Json::object({{"item", result.item}, {"consumed", result.consumed}, {"count", result.count}, {"replayed", result.replayed}});
}
}  // namespace krtu
