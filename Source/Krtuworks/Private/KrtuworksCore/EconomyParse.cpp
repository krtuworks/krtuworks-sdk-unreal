#include "EconomyParse.h"

#include <utility>

namespace krtu::detail::eco
{
std::string text(const Json& value)
{
    if (value.isString()) return value.asString();
    if (value.isNull()) return std::string();
    return value.dump();
}

std::optional<std::string> textOrNothing(const Json& value)
{
    return value.isString() ? std::optional<std::string>(value.asString()) : std::nullopt;
}

int whole(const Json& value)
{
    return value.isInteger() ? static_cast<int>(value.asInt()) : 0;
}

std::int64_t wholeLong(const Json& value)
{
    return value.isInteger() ? value.asInt() : 0;
}

std::optional<std::int64_t> wholeOrNothing(const Json& value)
{
    return value.isInteger() ? std::optional<std::int64_t>(value.asInt()) : std::nullopt;
}

static std::optional<CatalogInstead> insteadOf(const Json& value)
{
    if (!value.isObject()) return std::nullopt;
    return CatalogInstead{text(value["currency"]), wholeLong(value["amount"]), text(value["name"])};
}

Json wholeJson(const std::optional<std::int64_t>& value)
{
    return value ? Json(*value) : Json();
}

bool yes(const Json& value)
{
    return value.isBool() && value.asBool();
}

Json textJson(const std::optional<std::string>& value)
{
    return value ? Json(*value) : Json();
}

/// The group a stored fill belongs to: a record written before slot groups names none and is the default group's.
std::string groupOf(const Json& fill)
{
    return textOrNothing(fill["group"]).value_or(defaultGroup);
}

/// The key of a slot in the pending sets: a slot is its group and its number.
std::string slotKey(const std::string& group, int index)
{
    return group + "/" + std::to_string(index);
}

/// The slots of one group in a kept answer: the default group's are `slots`, every group's are in `slotGroups`; null when there are none.
const Json* slotsOfGroup(const Json& inventory, const std::string& group)
{
    for (const auto& g : inventory["slotGroups"].items())
        if (g.isObject() && text(g["key"]) == group) return &g["slots"];
    return group == defaultGroup ? &inventory["slots"] : nullptr;
}

/// Writes `slot` over the slot of the same number in its group (and in `slots` when it is the default group's).
void replaceSlot(Json& inventory, const std::string& group, const Json& slot)
{
    if (!slot["index"].isInteger()) return;
    const auto write = [&slot](Json& slots)
    {
        for (auto& s : slots.items())
            if (s.isObject() && s["index"].isInteger() && s["index"].asInt() == slot["index"].asInt()) s = slot;
    };
    for (auto& g : inventory["slotGroups"].items())
        if (g.isObject() && text(g["key"]) == group) write(g["slots"]);
    if (group == defaultGroup) write(inventory["slots"]);
}

EconomySlot slotOf(const Json& raw, const std::string& group)
{
    EconomySlot slot;
    slot.group = group;
    slot.index = whole(raw["index"]);
    slot.emptyVersion = text(raw["emptyVersion"]);
    slot.state = text(raw["state"]);
    slot.fillable = yes(raw["fillable"]);
    slot.item = textOrNothing(raw["item"]);
    slot.instanceId = textOrNothing(raw["instanceId"]);
    slot.pendingFill = false;
    return slot;
}

EconomyWallet walletOf(const Json& raw)
{
    return EconomyWallet{text(raw["currency"]), text(raw["balance"])};
}

EconomyCatalog catalogOf(const Json& raw)
{
    EconomyCatalog catalog;
    for (const auto& p : raw["products"].items())
    {
        if (!p.isObject()) continue;
        CatalogProduct product;
        product.key = text(p["key"]);
        product.name = text(p["name"]);
        product.type = textOrNothing(p["type"]).value_or("NON_CONSUMABLE");
        product.period = textOrNothing(p["period"]);
        if (p["subscription"].isObject())
        {
            product.subscriptionState = textOrNothing(p["subscription"]["state"]);
            product.subscriptionAccessUntil = textOrNothing(p["subscription"]["accessUntil"]);
            product.subscriptionAutoRenew = yes(p["subscription"]["autoRenew"]);
        }
        product.seasonBound = yes(p["seasonBound"]);
        if (product.seasonBound) product.seasonTrack = textOrNothing(p["seasonTrack"]).value_or("main");
        for (const auto& c : p["contents"].items())
            if (c.isObject()) product.contents.push_back(CatalogContent{text(c["item"]), text(c["name"]), text(c["kind"]), whole(c["qty"]), textOrNothing(c["currency"]), wholeOrNothing(c["amount"]), insteadOf(c["ifOwned"])});
        product.offerId = textOrNothing(p["offerId"]);
        if (p["price"].isObject())
        {
            const auto& price = p["price"];
            product.price = CatalogPrice{text(price["currency"]), wholeLong(price["amountMinor"]), whole(price["currencyDecimals"]), text(price["source"])};
        }
        product.available = yes(p["available"]);
        product.unavailable = textOrNothing(p["unavailable"]);
        product.storeProductId = p["store"].isObject() ? textOrNothing(p["store"]["productId"]) : std::nullopt;
        if (p["storeExtras"].isObject()) product.storeExtras = p["storeExtras"];
        catalog.products.push_back(std::move(product));
    }
    for (const auto& i : raw["items"].items())
    {
        if (!i.isObject()) continue;
        CatalogItem item{text(i["key"]), text(i["name"]), text(i["kind"]), std::nullopt};
        if (i["price"].isObject()) item.price = TokenPrice{text(i["price"]["currency"]), wholeLong(i["price"]["amount"])};
        catalog.items.push_back(std::move(item));
    }
    catalog.serverTime = text(raw["serverTime"]);
    return catalog;
}

bool purchaseFinal(const std::string& status)
{
    return status == PurchaseStatus::Completed || status == PurchaseStatus::Canceled || status == PurchaseStatus::Expired || status == PurchaseStatus::Failed ||
           status == PurchaseStatus::NotCompleted || status == PurchaseStatus::Refunded || status == PurchaseStatus::RefundInProgress;
}

bool purchaseInProgress(const std::string& status)
{
    return status == PurchaseStatus::Starting || status == PurchaseStatus::AwaitingApproval || status == PurchaseStatus::Processing;
}

EconomyInventory inventoryOf(const Json& raw, bool stale, const std::set<std::string>& pendingSlots)
{
    EconomyInventory inventory;
    inventory.enabled = yes(raw["enabled"]);
    inventory.capacity = whole(raw["capacity"]);
    for (const auto& s : raw["slots"].items())
        if (s.isObject())
        {
            auto slot = slotOf(s);
            slot.pendingFill = pendingSlots.count(slotKey(slot.group, slot.index)) > 0;
            inventory.slots.push_back(std::move(slot));
        }
    if (raw["slotGroups"].isArray())
    {
        for (const auto& g : raw["slotGroups"].items())
        {
            if (!g.isObject()) continue;
            EconomySlotGroup group{text(g["key"]), text(g["name"]), whole(g["capacity"]), {}};
            for (const auto& s : g["slots"].items())
                if (s.isObject())
                {
                    auto slot = slotOf(s, group.key);
                    slot.pendingFill = pendingSlots.count(slotKey(group.key, slot.index)) > 0;
                    group.slots.push_back(std::move(slot));
                }
            inventory.slotGroups.push_back(std::move(group));
        }
    }
    else if (!inventory.slots.empty())
    {
        // an answer without groups is the one bank of an app that never had them
        inventory.slotGroups.push_back(EconomySlotGroup{defaultGroup, "Default", inventory.capacity, inventory.slots});
    }
    for (const auto& p : raw["pending"].items())
        if (p.isObject()) inventory.pending.push_back(PendingAbility{text(p["instanceId"]), text(p["item"])});
    for (const auto& w : raw["wallets"].items())
        if (w.isObject()) inventory.wallets.push_back(walletOf(w));
    for (const auto& k : raw["stacks"].items())
        if (k.isObject()) inventory.stacks.push_back(ItemStack{text(k["item"]), wholeLong(k["count"])});
    for (const auto& o : raw["owned"].items())
        if (o.isObject()) inventory.owned.push_back(OwnedItem{text(o["item"]), textOrNothing(o["scope"])});
    const auto seasonOf = [](const Json& season) { return EconomySeason{text(season["key"]), text(season["name"]), textOrNothing(season["theme"]), text(season["startsAt"]), text(season["endsAt"]), yes(season["salesOpen"])}; };
    if (raw["season"].isObject()) inventory.season = seasonOf(raw["season"]);
    for (const auto& member : raw["seasons"].members())
        inventory.seasons[member.first] = member.second.isObject() ? std::optional<EconomySeason>(seasonOf(member.second)) : std::nullopt;
    if (inventory.seasons.find("main") == inventory.seasons.end()) inventory.seasons["main"] = inventory.season;
    for (const auto& entry : inventory.seasons)
        inventory.currentSeasons[entry.first] = entry.second ? std::optional<std::string>(entry.second->key) : std::nullopt;
    inventory.purchaseBan = yes(raw["purchaseBan"]);
    inventory.serverTime = text(raw["serverTime"]);
    inventory.stale = stale;
    return inventory;
}

Purchase purchaseOf(const Json& raw)
{
    Purchase purchase;
    purchase.id = text(raw["id"]);
    purchase.requestId = text(raw["requestId"]);
    purchase.steamOrderId = text(raw["steamOrderId"]);
    purchase.status = text(raw["status"]);
    purchase.product = text(raw["product"]);
    purchase.name = text(raw["name"]);
    purchase.currency = text(raw["currency"]);
    purchase.amountMinor = wholeLong(raw["amountMinor"]);
    purchase.currencyDecimals = whole(raw["currencyDecimals"]);
    purchase.createdAt = text(raw["createdAt"]);
    purchase.failure = textOrNothing(raw["failure"]);
    purchase.supportUrl = textOrNothing(raw["supportUrl"]);
    if (raw["granted"].isArray())
    {
        std::vector<PurchaseGrant> granted;
        for (const auto& g : raw["granted"].items())
        {
            if (!g.isObject()) continue;
            PurchaseGrant grant{text(g["item"]), textOrNothing(g["scope"]), {}, std::nullopt, textOrNothing(g["currency"]), wholeOrNothing(g["amount"]), textOrNothing(g["insteadOf"])};
            if (const auto qty = wholeOrNothing(g["qty"])) grant.qty = static_cast<int>(*qty);
            for (const auto& id : g["instanceIds"].items()) grant.instanceIds.push_back(text(id));
            granted.push_back(std::move(grant));
        }
        purchase.granted = std::move(granted);
    }
    if (raw["store"].isObject())
    {
        const auto& store = raw["store"];
        purchase.store = PurchaseStore{text(store["store"]), text(store["productId"]), text(store["accountToken"]), std::nullopt};
        if (store["extras"].isObject()) purchase.store->extras = store["extras"];
    }
    if (raw["duplicate"].isObject()) purchase.duplicate = PurchaseDuplicate{text(raw["duplicate"]["action"]), textOrNothing(raw["duplicate"]["transactionId"])};
    return purchase;
}
}  // namespace krtu::detail::eco
