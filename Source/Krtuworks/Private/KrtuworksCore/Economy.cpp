#include "Economy.h"

#include <algorithm>
#include <cstdio>
#include <sstream>
#include <limits>
#include <stdexcept>
#include <utility>

namespace krtu::detail
{
namespace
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

bool yes(const Json& value)
{
    return value.isBool() && value.asBool();
}

Json textJson(const std::optional<std::string>& value)
{
    return value ? Json(*value) : Json();
}

EconomySlot slotOf(const Json& raw)
{
    EconomySlot slot;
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
        product.seasonBound = yes(p["seasonBound"]);
        for (const auto& c : p["contents"].items())
            if (c.isObject()) product.contents.push_back(CatalogContent{text(c["item"]), text(c["name"]), text(c["kind"]), whole(c["qty"])});
        product.offerId = textOrNothing(p["offerId"]);
        if (p["price"].isObject())
        {
            const auto& price = p["price"];
            product.price = CatalogPrice{text(price["currency"]), wholeLong(price["amountMinor"]), whole(price["currencyDecimals"]), text(price["source"])};
        }
        product.available = yes(p["available"]);
        product.unavailable = textOrNothing(p["unavailable"]);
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

Purchase purchaseIn(const Answer& answer)
{
    return purchaseOf(answer.body()["purchase"]);
}

bool noAnswer(const Error& err)
{
    return err.status() == 0 && err.code() != "context_changed";
}

/// The purchase a `503 steam_unavailable` names (the server opened it, Steam could not be reached).
std::optional<std::string> purchaseIdIn(const Error& err)
{
    return err.code() == "steam_unavailable" ? err.details().getString("purchaseId") : std::nullopt;
}

std::string pathOf(const std::string& purchaseId, const char* action)
{
    return "/v1/me/economy/purchases/" + urlEncode(purchaseId) + action;
}
}  // namespace

bool purchaseFinal(const std::string& status)
{
    return status == PurchaseStatus::Completed || status == PurchaseStatus::Canceled || status == PurchaseStatus::Expired || status == PurchaseStatus::Failed ||
           status == PurchaseStatus::NotCompleted || status == PurchaseStatus::Refunded || status == PurchaseStatus::RefundInProgress;
}

bool purchaseInProgress(const std::string& status)
{
    return status == PurchaseStatus::Starting || status == PurchaseStatus::AwaitingApproval || status == PurchaseStatus::Processing;
}

EconomyInventory inventoryOf(const Json& raw, bool stale, const std::set<int>& pendingSlots)
{
    EconomyInventory inventory;
    inventory.enabled = yes(raw["enabled"]);
    inventory.capacity = whole(raw["capacity"]);
    for (const auto& s : raw["slots"].items())
        if (s.isObject())
        {
            auto slot = slotOf(s);
            slot.pendingFill = pendingSlots.count(slot.index) > 0;
            inventory.slots.push_back(std::move(slot));
        }
    for (const auto& p : raw["pending"].items())
        if (p.isObject()) inventory.pending.push_back(PendingAbility{text(p["instanceId"]), text(p["item"])});
    for (const auto& w : raw["wallets"].items())
        if (w.isObject()) inventory.wallets.push_back(walletOf(w));
    for (const auto& o : raw["owned"].items())
        if (o.isObject()) inventory.owned.push_back(OwnedItem{text(o["item"]), textOrNothing(o["scope"])});
    if (raw["season"].isObject())
    {
        const auto& season = raw["season"];
        inventory.season = EconomySeason{text(season["key"]), text(season["startsAt"]), text(season["endsAt"]), yes(season["salesOpen"])};
    }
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
            PurchaseGrant grant{text(g["item"]), textOrNothing(g["scope"]), {}};
            for (const auto& id : g["instanceIds"].items()) grant.instanceIds.push_back(text(id));
            granted.push_back(std::move(grant));
        }
        purchase.granted = std::move(granted);
    }
    return purchase;
}

Economy::Economy(const Resolved& opts, Api& api, KeyValueStore& store, Identity& identity, SessionId sessionId,
    std::function<bool(const std::string& module)> moduleOn, PlatformPurchases* platform, const CancelToken& stop)
    : opts_(opts), api_(api), store_(store), identity_(identity), sessionId_(std::move(sessionId)), moduleOn_(std::move(moduleOn)), platform_(platform), stop_(stop)
{
}

void Economy::setChangedHandler(std::function<void(const std::string& owner, const EconomyInventory&)> handler)
{
    std::lock_guard<std::mutex> lock(handlerMutex_);
    changed_ = std::move(handler);
}

std::string Economy::player() const
{
    const auto current = identity_.player();
    if (!current) throw Error("signed_out", "No player is signed in.");
    return current->subject;
}

void Economy::stillOwner(const std::string& owner, int turn) const
{
    const auto current = identity_.player();
    if (!current || current->subject != owner || identity_.generation() != turn)
        throw Error("context_changed", "The player changed while the purchase ran; nothing more was sent.");
}

Answer Economy::call(const std::string& owner, std::optional<int> turn, const std::string& path, const std::string& method, std::optional<Json> json, QueryFields query)
{
    PlayerCall request;
    request.method = method;
    request.json = std::move(json);
    request.query = std::move(query);
    request.owner = owner;
    request.expectGeneration = turn;
    return api_.player(path, request);
}

// ── Inventory, catalog, purchases ─────────────────────────────────────────

EconomyInventory Economy::inventory()
{
    const auto owner = player();
    dropExpiredFills(owner);
    resumePendingFills(owner);
    const auto seq = begin(owner);
    Json raw;
    try
    {
        raw = call(owner, std::nullopt, "/v1/me/economy").body();
    }
    catch (...)
    {
        finish(owner, seq);
        throw;
    }
    return answered(owner, seq, raw);
}

EconomyInventory Economy::answered(const std::string& owner, std::int64_t seq, const Json& raw)
{
    const auto key = "krtu:" + opts_.clientId + ":economy:" + owner;
    std::optional<EconomyInventory> aside;
    std::pair<std::optional<Json>, bool> outcome{std::nullopt, false};
    {
        const auto lock = NamedLocks::take(key + ":lock");
        const auto wrote = leave(owner, seq, false).wrote;
        if (wrote || !pendingFills(owner).empty()) aside = setAsideLocked(owner, raw);
        else outcome = keepLocked(owner, seq, [&raw](const std::optional<Json>&) { return std::optional<Json>(raw); }, false);
    }
    if (aside) return *aside;
    const auto told = tell(owner, outcome, false);
    return told.first ? *told.first : inventoryOf(raw, false, pendingSlots(owner));
}

std::int64_t Economy::begin(const std::string& owner)
{
    const auto key = "krtu:" + opts_.clientId + ":economy:" + owner;
    const auto lock = NamedLocks::take(key + ":lock");
    const auto stored = store_.get(key + ":seq");
    const auto parsed = stored ? Json::parse(*stored) : std::nullopt;
    const std::int64_t next = (parsed && parsed->isInteger() ? parsed->asInt() : 0) + 1;
    store_.set(key + ":seq", std::to_string(next));
    const auto now = opts_.wallClockMs();
    auto flights = flightsOf(key);
    flights.erase(std::remove_if(flights.begin(), flights.end(), [now](const FlightRecord& f) { return now - f.at >= kFlightLifetimeMs; }), flights.end());
    for (auto& other : flights) other.overlapped = true;
    flights.push_back({next, now, flights.size() > 0});
    saveFlights(key, flights);
    return next;
}

std::vector<Economy::FlightRecord> Economy::flightsOf(const std::string& key)
{
    std::vector<FlightRecord> out;
    const auto stored = store_.get(key + ":flights");
    if (!stored) return out;
    std::stringstream lines(*stored);
    std::string item;
    while (std::getline(lines, item, ';'))
    {
        FlightRecord record;
        char o = '0';
        char w = '0';
        if (std::sscanf(item.c_str(), "%lld:%lld:%c:%c", reinterpret_cast<long long*>(&record.seq), reinterpret_cast<long long*>(&record.at), &o, &w) == 4)
        {
            record.overlapped = o == '1';
            record.wrote = w == '1';
            out.push_back(record);
        }
    }
    return out;
}

void Economy::saveFlights(const std::string& key, const std::vector<FlightRecord>& flights)
{
    if (flights.empty())
    {
        store_.remove(key + ":flights");
        return;
    }
    std::string text;
    for (const auto& f : flights) text += std::to_string(f.seq) + ":" + std::to_string(f.at) + ":" + (f.overlapped ? "1" : "0") + ":" + (f.wrote ? "1" : "0") + ";";
    store_.set(key + ":flights", text);
}

Economy::Verdict Economy::finish(const std::string& owner, std::int64_t seq, bool succeeded)
{
    const auto lock = NamedLocks::take("krtu:" + opts_.clientId + ":economy:" + owner + ":lock");
    return leave(owner, seq, succeeded);
}

Economy::Verdict Economy::leave(const std::string& owner, std::int64_t seq, bool succeeded)
{
    const auto key = "krtu:" + opts_.clientId + ":economy:" + owner;
    auto flights = flightsOf(key);
    Verdict verdict{true, true};
    for (const auto& f : flights)
        if (f.seq == seq) verdict = {f.overlapped, f.wrote};
    flights.erase(std::remove_if(flights.begin(), flights.end(), [seq](const FlightRecord& f) { return f.seq == seq; }), flights.end());
    if (succeeded)
        for (auto& f : flights) f.wrote = true;
    saveFlights(key, flights);
    return verdict;
}

EconomyInventory Economy::setAsideLocked(const std::string& owner, const Json& raw)
{
    const auto current = kept(owner);
    const auto pending = pendingSlots(owner);
    if (!current) return inventoryOf(raw, true, pending);
    store_.set("krtu:" + opts_.clientId + ":economy:" + owner + ":resync", "1");
    return inventoryOf(*current, true, pending);
}

std::pair<std::optional<EconomyInventory>, bool> Economy::keepIfNewer(const std::string& owner, std::int64_t seq,
    const std::function<std::optional<Json>(const std::optional<Json>&)>& build, bool carryResync, bool unsure, const std::string& ended)
{
    std::pair<std::optional<Json>, bool> outcome;
    {
        const auto lock = NamedLocks::take("krtu:" + opts_.clientId + ":economy:" + owner + ":lock");
        outcome = keepLocked(owner, seq, build, carryResync);
    }
    return tell(owner, outcome, unsure, ended);
}

std::pair<std::optional<Json>, bool> Economy::keepLocked(const std::string& owner, std::int64_t seq,
    const std::function<std::optional<Json>(const std::optional<Json>&)>& build, bool carryResync)
{
    const auto key = "krtu:" + opts_.clientId + ":economy:" + owner;
    const auto current = kept(owner);
    const auto appliedText = store_.get(key + ":applied");
    const auto applied = appliedText ? Json::parse(*appliedText) : std::nullopt;
    if (current && applied && applied->isInteger() && applied->asInt() >= seq) return {current, false};
    auto raw = build(current);
    if (!raw) return {std::nullopt, false};
    store_.set(key, raw->dump());
    store_.set(key + ":applied", std::to_string(seq));
    if (!carryResync) store_.remove(key + ":resync");
    return {raw, true};
}

std::set<int> Economy::pendingSlots(const std::string& owner, const std::string& ended)
{
    std::set<int> slots;
    for (const auto& p : pendingFills(owner))
        if (text(p["requestId"]) != ended) slots.insert(static_cast<int>(p["index"].asInt()));
    return slots;
}

std::pair<std::optional<EconomyInventory>, bool> Economy::tell(const std::string& owner, const std::pair<std::optional<Json>, bool>& outcome, bool unsure, const std::string& ended)
{
    if (!outcome.first) return {std::nullopt, false};
    const auto pending = pendingSlots(owner, ended);
    auto fresh = inventoryOf(*outcome.first, false, pending);
    // An answer whose balance may be the older one is told as stale until the read that follows it has answered.
    const auto told = inventoryOf(*outcome.first, unsure, pending);
    if (outcome.second)
    {
        std::function<void(const std::string&, const EconomyInventory&)> handler;
        {
            std::lock_guard<std::mutex> lock(handlerMutex_);
            handler = changed_;
        }
        // The answer is the owner's: another player who signed in meanwhile hears nothing of it.
        const auto playing = identity_.player();
        if (handler && playing && playing->subject == owner) quietly([&handler, &owner, &told] { handler(owner, told); });
    }
    return {fresh, outcome.second};
}

std::optional<Json> Economy::kept(const std::string& owner)
{
    const auto stored = store_.get("krtu:" + opts_.clientId + ":economy:" + owner);
    if (!stored) return std::nullopt;
    auto parsed = Json::parse(*stored);
    if (!parsed || !parsed->isObject()) return std::nullopt;
    return parsed;
}

std::optional<EconomyInventory> Economy::keptInventory()
{
    const auto current = identity_.player();
    if (!current) return std::nullopt;
    const auto copy = kept(current->subject);
    const auto still = identity_.player();
    if (!copy || !still || still->subject != current->subject) return std::nullopt;
    return inventoryOf(*copy, true, pendingSlots(current->subject));
}

EconomyCatalog Economy::catalog()
{
    const auto owner = player();
    const auto session = opts_.game() && opts_.platform == "STEAM" ? sessionId_(false) : std::nullopt;
    return catalogOf(call(owner, std::nullopt, "/v1/me/economy/catalog", "GET", std::nullopt, {{"sessionId", session}}).body());
}

Purchase Economy::purchaseById(const std::string& id)
{
    return purchaseIn(call(player(), std::nullopt, "/v1/me/economy/purchases/" + urlEncode(id)));
}

std::vector<Purchase> Economy::purchases(int limit)
{
    return list(player(), std::nullopt, limit, std::nullopt);
}

std::vector<Purchase> Economy::list(const std::string& owner, std::optional<int> turn, std::optional<int> limit, const std::optional<std::string>& requestId)
{
    const auto answer = call(owner, turn, "/v1/me/economy/purchases", "GET", std::nullopt,
        {{"limit", limit ? std::optional<std::string>(std::to_string(*limit)) : std::nullopt}, {"requestId", requestId}});
    std::vector<Purchase> out;
    for (const auto& item : answer.body()["purchases"].items())
        if (item.isObject()) out.push_back(purchaseOf(item));
    return out;
}

SlotFillResult Economy::fillSlot(int index, const std::string& itemKey)
{
    const auto owner = player();
    return tracked(owner + ":" + std::to_string(index), itemKey, [this, owner, index, &itemKey] { return fillOnce(owner, index, itemKey); });
}

std::shared_ptr<Economy::Running> Economy::claim(const std::string& id, const std::string& itemKey, bool& mine)
{
    std::lock_guard<std::mutex> lock(fillsMutex_);
    const auto found = fills_.find(id);
    mine = found == fills_.end();
    if (!mine) return found->second;
    auto running = std::make_shared<Running>();
    running->itemKey = itemKey;
    fills_[id] = running;
    return running;
}

void Economy::release(const std::string& id, const std::shared_ptr<Running>& running, std::optional<SlotFillResult> result, std::exception_ptr error)
{
    {
        std::lock_guard<std::mutex> lock(fillsMutex_);
        fills_.erase(id);
    }
    {
        std::lock_guard<std::mutex> lock(running->mutex);
        running->result = std::move(result);
        running->error = error;
        running->done = true;
    }
    running->ended.notify_all();
}

SlotFillResult Economy::tracked(const std::string& id, const std::string& itemKey, const std::function<SlotFillResult()>& run)
{
    for (;;)
    {
        bool mine = false;
        const auto running = claim(id, itemKey, mine);
        if (!mine)
        {
            std::unique_lock<std::mutex> lock(running->mutex);
            running->ended.wait(lock, [&running] { return running->done; });
            if (running->itemKey != itemKey) continue;
            if (running->error) std::rethrow_exception(running->error);
            return *running->result;
        }
        try
        {
            auto result = run();
            release(id, running, result, nullptr);
            return result;
        }
        catch (...)
        {
            release(id, running, std::nullopt, std::current_exception());
            throw;
        }
    }
}

void Economy::resumePendingFills(const std::string& owner)
{
    for (const auto& fill : pendingFills(owner))
    {
        const auto id = owner + ":" + std::to_string(fill["index"].asInt());
        bool mine = false;
        const auto running = claim(id, text(fill["itemKey"]), mine);
        if (!mine) continue;
        try
        {
            release(id, running, sendFill(owner, fill, true, 1), nullptr);
        }
        catch (...)
        {
            release(id, running, std::nullopt, std::current_exception());
        }
    }
}

namespace
{
bool young(const Json& fill, std::int64_t now, std::int64_t maxAgeMs)
{
    // A record made in the future (the device clock was set back) is expired too.
    if (!fill["createdAt"].isInteger()) return false;
    const auto age = now - fill["createdAt"].asInt();
    return age >= 0 && age < maxAgeMs;
}
}  // namespace

Economy::FillClaim Economy::claimFill(const std::string& owner, int index, const std::string& itemKey, bool readTried)
{
    const auto key = "krtu:" + opts_.clientId + ":economy:" + owner;
    const auto lock = NamedLocks::take(key + ":lock");
    const auto now = opts_.wallClockMs();
    const auto all = storedFills(owner);
    for (const auto& p : all)
        if (p["index"].asInt() == index && young(p, now, opts_.pendingFillMaxAgeMs)) return FillClaim{p, std::nullopt, false, true};
    const auto copy = kept(owner);
    if (!copy) return FillClaim{std::nullopt, std::nullopt, true, false};
    if (!readTried && store_.get(key + ":resync")) return FillClaim{std::nullopt, std::nullopt, true, true};
    const Json* slot = nullptr;
    for (const auto& s : (*copy)["slots"].items())
        if (s.isObject() && s["index"].isInteger() && s["index"].asInt() == index) slot = &s;
    if (slot == nullptr) throw std::invalid_argument("fillSlot: the inventory has no slot " + std::to_string(index));
    const auto fill = Json::object({{"index", index}, {"itemKey", itemKey}, {"emptyVersion", text((*slot)["emptyVersion"])}, {"requestId", uuidV7()}, {"createdAt", now}});
    auto rest = Json::array();
    for (const auto& p : all)
        if (p["index"].asInt() != index) rest.push(p);
    rest.push(fill);
    store_.set(key + ":fills", rest.dump());
    return FillClaim{std::nullopt, fill, false, true};
}

SlotFillResult Economy::fillOnce(const std::string& owner, int index, const std::string& itemKey)
{
    bool readTried = false;
    for (;;)
    {
        dropExpiredFills(owner);
        const auto step = claimFill(owner, index, itemKey, readTried);
        if (step.fill) return sendFill(owner, *step.fill, false, fillSendAttempts);
        if (step.pending)
        {
            // The earlier fill of this slot has no known end yet: it is sent again as it was, never as a new request.
            const auto& pending = *step.pending;
            std::exception_ptr failure;
            try
            {
                auto earlier = sendFill(owner, pending, true, fillSendAttempts);
                if (text(pending["itemKey"]) == itemKey) return earlier;
            }
            catch (...)
            {
                failure = std::current_exception();
            }
            if (failure)
            {
                bool ended = true;
                for (const auto& p : pendingFills(owner)) ended = ended && text(p["requestId"]) != text(pending["requestId"]);
                if (text(pending["itemKey"]) == itemKey || !ended) std::rethrow_exception(failure);
            }
            continue;
        }
        // No copy, or one a fill answered late left unsure: read it first (a read that fails leaves the copy as it is: a stale
        // version is refused without a charge).
        if (step.hadCopy) quietly([this] { inventory(); });
        else inventory();
        readTried = true;
    }
}

std::vector<Json> Economy::storedFills(const std::string& owner)
{
    const auto stored = store_.get("krtu:" + opts_.clientId + ":economy:" + owner + ":fills");
    const auto parsed = stored ? Json::parse(*stored) : std::nullopt;
    std::vector<Json> out;
    if (parsed && parsed->isArray())
        for (const auto& f : parsed->items())
            if (f.isObject() && f["index"].isInteger()) out.push_back(f);
    return out;
}


std::vector<Json> Economy::pendingFills(const std::string& owner)
{
    std::vector<Json> out;
    const auto now = opts_.wallClockMs();
    for (auto& f : storedFills(owner))
        if (young(f, now, opts_.pendingFillMaxAgeMs)) out.push_back(std::move(f));
    return out;
}

void Economy::dropPendingFill(const std::string& owner, const std::string& requestId, bool tellIt)
{
    const auto key = "krtu:" + opts_.clientId + ":economy:" + owner;
    {
        const auto lock = NamedLocks::take(key + ":lock");
        auto rest = Json::array();
        std::size_t left = 0;
        for (const auto& p : storedFills(owner))
            if (text(p["requestId"]) != requestId)
            {
                rest.push(p);
                ++left;
            }
        if (left == 0) store_.remove(key + ":fills");
        else store_.set(key + ":fills", rest.dump());
    }
    if (tellIt) announce(owner);
}

void Economy::dropExpiredFills(const std::string& owner)
{
    const auto key = "krtu:" + opts_.clientId + ":economy:" + owner;
    bool dropped = false;
    {
        const auto lock = NamedLocks::take(key + ":lock");
        const auto now = opts_.wallClockMs();
        auto live = Json::array();
        std::size_t kept_ = 0;
        const auto all = storedFills(owner);
        for (const auto& f : all)
            if (young(f, now, opts_.pendingFillMaxAgeMs))
            {
                live.push(f);
                ++kept_;
            }
        dropped = kept_ != all.size();
        if (dropped)
        {
            if (kept_ == 0) store_.remove(key + ":fills");
            else store_.set(key + ":fills", live.dump());
            if (kept(owner)) store_.set(key + ":resync", "1");
        }
    }
    if (dropped) announce(owner);
}

void Economy::announce(const std::string& owner)
{
    const auto key = "krtu:" + opts_.clientId + ":economy:" + owner;
    const auto copy = kept(owner);
    if (!copy) return;
    const auto told = inventoryOf(*copy, store_.get(key + ":resync").has_value(), pendingSlots(owner));
    std::function<void(const std::string&, const EconomyInventory&)> handler;
    {
        std::lock_guard<std::mutex> lock(handlerMutex_);
        handler = changed_;
    }
    const auto playing = identity_.player();
    if (handler && playing && playing->subject == owner) quietly([&handler, &owner, &told] { handler(owner, told); });
}

SlotFillResult Economy::sendFill(const std::string& owner, const Json& fill, bool resumed, std::size_t maxSends)
{
    const auto requestId = text(fill["requestId"]);
    // The answer of an earlier send may have been lost: the copy is read again once the end is known.
    bool uncertain = resumed;
    for (std::size_t sent = 1;; ++sent)
    {
        const auto playing = identity_.player();
        if (!playing || playing->subject != owner)
        {
            dropPendingFill(owner, requestId, true);
            throw Error("signed_out", "No player is signed in.");
        }
        if (!young(fill, opts_.wallClockMs(), opts_.pendingFillMaxAgeMs))
        {
            // Too old to send (a long wait, a sleeping device, a clock set back): the server's truth is read instead.
            dropExpiredFills(owner);
            dropPendingFill(owner, requestId, true);
            // One independent read, never a new send: a game that only listens to the change callback shows the server's state. A failed read keeps the copy marked stale.
            quietly([this] { inventory(); });
            throw Error("fill_expired", "The fill is too old to be sent again; the inventory is read for the current state.");
        }
        std::exception_ptr last;
        try
        {
            auto result = sendFillOnce(owner, fill);
            dropPendingFill(owner, requestId, false);
            if (uncertain || store_.get("krtu:" + opts_.clientId + ":economy:" + owner + ":resync")) quietly([this] { inventory(); });
            return result;
        }
        catch (const Error& err)
        {
            if (!mayHaveReachedServer(err))
            {
                dropPendingFill(owner, requestId, true);
                if (uncertain || err.code() == "slot_version_stale") quietly([this] { inventory(); });
                throw;
            }
            last = std::current_exception();
        }
        catch (...)
        {
            // Not an answer of the server (the call was cut short on this side): nothing says the fill was not committed.
            last = std::current_exception();
        }
        if (!uncertain)
        {
            uncertain = true;
            markResync(owner);
            announce(owner);
        }
        if (sent >= maxSends) std::rethrow_exception(last);
        opts_.delay(std::chrono::milliseconds(fillRetryWaitsMs[sent - 1]), stop_);
    }
}

SlotFillResult Economy::sendFillOnce(const std::string& owner, const Json& fill)
{
    const auto seq = begin(owner);
    const auto index = static_cast<int>(fill["index"].asInt());
    Answer answer;
    try
    {
        answer = call(owner, std::nullopt, "/v1/me/economy/slots/" + std::to_string(index) + "/fill", "POST",
            Json::object({{"itemKey", fill["itemKey"]}, {"emptyVersion", fill["emptyVersion"]}, {"requestId", fill["requestId"]}}));
    }
    catch (const Error& err)
    {
        // A fill that may have reached the server counts as a write: reads in flight may predate it.
        finish(owner, seq, mayHaveReachedServer(err));
        throw;
    }
    catch (...)
    {
        // Not an answer of the server (the call was cut short on this side): nothing says the fill was not committed.
        finish(owner, seq, true);
        throw;
    }
    const auto overlapped = finish(owner, seq, true).overlapped;
    const auto& raw = answer.body();
    SlotFillResult result;
    result.slot = slotOf(raw["slot"]);
    if (raw["wallet"].isObject()) result.wallet = walletOf(raw["wallet"]);
    result.instanceId = text(raw["instanceId"]);
    result.replayed = yes(raw["replayed"]);
    const auto outcome = keepIfNewer(owner, seq, [&raw](const std::optional<Json>& current) { return current ? std::optional<Json>(patched(*current, raw)) : std::nullopt; }, true, overlapped, text(fill["requestId"]));
    if (!outcome.second)
    {
        // An answer newer than this fill is in the copy already. The slot this fill filled is written into it (only while the
        // copy still shows that slot empty at the version the fill named); the balance cannot be told (the server's commit order
        // is not the answer order), so the copy is marked for a new read, tried now and again before the next fill.
        keepFilledSlot(owner, raw, text(fill["emptyVersion"]));
    }
    else if (overlapped)
    {
        // Another request of this device was in flight with this one: the server may have committed them in the other order, so this
        // answer's balance can be the older one. The copy is marked and read again (the answer order cannot tell).
        markResync(owner);
    }
    return result;
}

bool Economy::mayHaveReachedServer(const Error& err)
{
    if (err.authLayer() || err.code() == "signed_out") return false;
    if (err.code() == "network_error") return true;
    return !(err.status() >= 400 && err.status() < 500);
}

void Economy::markResync(const std::string& owner)
{
    const auto key = "krtu:" + opts_.clientId + ":economy:" + owner;
    const auto lock = NamedLocks::take(key + ":lock");
    if (kept(owner)) store_.set(key + ":resync", "1");
}

void Economy::keepFilledSlot(const std::string& owner, const Json& fill, const std::string& emptyVersion)
{
    const auto key = "krtu:" + opts_.clientId + ":economy:" + owner;
    std::optional<EconomyInventory> told;
    {
        const auto lock = NamedLocks::take(key + ":lock");
        auto current = kept(owner);
        if (!current) return;
        if (fill["slot"].isObject() && fill["slot"]["index"].isInteger())
        {
            bool same = false;
            for (auto& s : (*current)["slots"].items())
            {
                if (s.isObject() && s["index"].isInteger() && s["index"].asInt() == fill["slot"]["index"].asInt() && text(s["state"]) == "EMPTY" && text(s["emptyVersion"]) == emptyVersion)
                {
                    s = fill["slot"];
                    same = true;
                }
            }
            if (same)
            {
                store_.set(key, current->dump());
                told = inventoryOf(*current, true, pendingSlots(owner));
            }
        }
        store_.set(key + ":resync", "1");
    }
    if (!told) return;
    std::function<void(const std::string&, const EconomyInventory&)> handler;
    {
        std::lock_guard<std::mutex> lock(handlerMutex_);
        handler = changed_;
    }
    const auto playing = identity_.player();
    if (handler && playing && playing->subject == owner) quietly([&handler, &owner, &told] { handler(owner, *told); });
}

Json Economy::patched(const Json& current, const Json& fill)
{
    auto copy = std::optional<Json>(current);
    if (fill["slot"].isObject())
        for (auto& s : (*copy)["slots"].items())
            if (s.isObject() && s["index"].isInteger() && fill["slot"]["index"].isInteger() && s["index"].asInt() == fill["slot"]["index"].asInt()) s = fill["slot"];
    if (fill["wallet"].isObject())
    {
        auto& wallets = (*copy)["wallets"];
        bool found = false;
        for (auto& w : wallets.items())
            if (w.isObject() && text(w["currency"]) == text(fill["wallet"]["currency"]))
            {
                w = fill["wallet"];
                found = true;
            }
        if (!found) wallets.push(fill["wallet"]);
    }
    return *copy;
}

// ── Real-money purchase (Steam) ───────────────────────────────────────────

void Economy::purchaseGate() const
{
    if (!moduleOn_("purchases") || !moduleOn_("sessions")) throw Error("module_disabled", "Purchases are off in this app.", 403);
}

Purchase Economy::startPurchase(const std::string& productKey, const std::string& offerId, const std::string& requestId, const std::optional<std::string>& language)
{
    purchaseGate();
    return start(player(), std::nullopt, productKey, offerId, requestId, language);
}

Purchase Economy::start(const std::string& owner, std::optional<int> turn, const std::string& productKey, const std::string& offerId, const std::string& requestId,
    const std::optional<std::string>& language)
{
    const auto session = sessionId_(true);
    if (!session) throw Error("session_not_open", "A purchase needs an open session; none could be opened.", 422);
    auto body = Json::object({{"productKey", productKey}, {"offerId", offerId}, {"requestId", requestId}, {"sessionId", *session}});
    if (language) body["language"] = *language;
    return purchaseIn(call(owner, turn, "/v1/me/economy/purchases", "POST", std::move(body)));
}

Purchase Economy::sendAuthorization(const std::string& purchaseId, const std::string& steamOrderId, bool authorized)
{
    return purchaseIn(call(player(), std::nullopt, pathOf(purchaseId, "/authorization"), "POST", Json::object({{"steamOrderId", steamOrderId}, {"authorized", authorized}})));
}

Purchase Economy::syncPurchase(const std::string& purchaseId)
{
    return sync(player(), std::nullopt, purchaseId);
}

Purchase Economy::sync(const std::string& owner, std::optional<int> turn, const std::string& purchaseId)
{
    return purchaseIn(call(owner, turn, pathOf(purchaseId, "/sync"), "POST", Json::object()));
}

Purchase Economy::cancelPurchase(const std::string& purchaseId)
{
    return cancel(player(), std::nullopt, purchaseId);
}

Purchase Economy::cancel(const std::string& owner, std::optional<int> turn, const std::string& purchaseId)
{
    return purchaseIn(call(owner, turn, pathOf(purchaseId, "/cancel"), "POST", Json::object()));
}

PurchaseResult Economy::purchase(const std::string& productKey, const std::string& offerId, const std::optional<std::string>& language)
{
    if (!opts_.game() || opts_.platform != "STEAM" || platform_ == nullptr || !platform_->canSell())
        throw Error("platform_not_supported", "Real-money purchases need Steam and its platform services.", 422);
    purchaseGate();
    const auto owner = player();
    const auto turn = identity_.generation();
    {
        std::lock_guard<std::mutex> lock(flowingMutex_);
        if (!flowing_.insert(owner).second) throw Error("purchase_in_progress", "A purchase of this player is still running on this device.", 409);
    }
    struct Release
    {
        Economy& economy;
        const std::string& owner;
        ~Release()
        {
            std::lock_guard<std::mutex> lock(economy.flowingMutex_);
            economy.flowing_.erase(owner);
        }
    } release{*this, owner};
    return flow(owner, turn, productKey, offerId, language);
}

PurchaseResult Economy::flow(const std::string& owner, int turn, const std::string& productKey, const std::string& offerId, const std::optional<std::string>& language)
{
    const auto requestId = uuidV7();
    record(owner, requestId,
        Json::object({{"productKey", productKey}, {"offerId", offerId}, {"startedAt", opts_.wallClockMs()}, {"purchaseId", Json()}, {"firstEmptyAt", Json()}}));
    std::optional<Purchase> opened;
    bool askSteam = false;
    try
    {
        opened = start(owner, turn, productKey, offerId, requestId, language);
    }
    catch (const Error& err)
    {
        if (err.code() == "context_changed") throw;  // the request may have reached the server: the record stays for the next launch
        const auto named = purchaseIdIn(err);
        if (!noAnswer(err) && !named)
        {
            record(owner, requestId, std::nullopt);
            const auto older = err.code() == "purchase_in_progress" ? err.details().getString("purchaseId") : std::nullopt;
            // The player started a new purchase while an older one is open: the server cancels it unless Steam saw it approved.
            if (older) quietly([this, &owner, turn, &older] { cancel(owner, turn, *older); });
            throw;
        }
        // The purchase may exist (Steam could not be reached, or the answer was lost): the same request id finds it.
        if (named) updateRecord(owner, requestId, [&named](Json& r) { r["purchaseId"] = *named; });
        try
        {
            opened = start(owner, turn, productKey, offerId, requestId, language);
            askSteam = true;
        }
        catch (const Error& again)
        {
            const auto id = purchaseIdIn(again);
            if (!noAnswer(again) && !id) throw;
            if (id) updateRecord(owner, requestId, [&id](Json& r) { r["purchaseId"] = *id; });
            return PurchaseResult{PurchaseStatus::Pending, std::nullopt};
        }
    }
    auto purchase = *opened;
    updateRecord(owner, requestId, [&purchase](Json& r) { r["purchaseId"] = purchase.id; });
    if (askSteam)
    {
        try
        {
            purchase = sync(owner, turn, purchase.id);
        }
        catch (const Error& err)
        {
            if (!err.retryable() || err.code() == "context_changed") throw;
        }
    }
    if (purchaseFinal(purchase.status)) return finish(owner, requestId, purchase);
    stillOwner(owner, turn);
    const auto authorized = platform_->waitAuthorization(purchase.steamOrderId, authorizationWait, stop_);
    stillOwner(owner, turn);
    if (!authorized) return PurchaseResult{PurchaseStatus::Pending, purchase};
    const auto answered = sendAuthorizationOnceMore(owner, turn, purchase, *authorized);
    if (!answered) return PurchaseResult{PurchaseStatus::Pending, std::nullopt};
    purchase = *answered;
    const auto until = opts_.wallClockMs() + pollFor.count();
    while (purchaseInProgress(purchase.status) && opts_.wallClockMs() < until)
    {
        opts_.delay(pollEvery, stop_);
        stillOwner(owner, turn);
        try
        {
            purchase = sync(owner, turn, purchase.id);
        }
        catch (const Error& err)
        {
            if (!err.retryable() || err.code() == "context_changed") throw;
        }
    }
    return purchaseFinal(purchase.status) ? finish(owner, requestId, purchase) : PurchaseResult{PurchaseStatus::Pending, purchase};
}

std::optional<Purchase> Economy::sendAuthorizationOnceMore(const std::string& owner, int turn, const Purchase& purchase, bool authorized)
{
    const auto body = Json::object({{"steamOrderId", purchase.steamOrderId}, {"authorized", authorized}});
    for (int attempt = 0; attempt < 2; ++attempt)
    {
        try
        {
            return purchaseIn(call(owner, turn, pathOf(purchase.id, "/authorization"), "POST", body));
        }
        catch (const Error& err)
        {
            if (!noAnswer(err)) throw;
        }
    }
    return std::nullopt;
}

PurchaseResult Economy::finish(const std::string& owner, const std::string& requestId, const Purchase& purchase)
{
    record(owner, requestId, std::nullopt);
    const auto current = identity_.player();
    if (purchase.status == PurchaseStatus::Completed && current && current->subject == owner) quietly([this] { inventory(); });
    return PurchaseResult{purchase.status, purchase};
}

// ── The device's records of unfinished purchases ───────────────────────────

Json Economy::records(const std::string& owner)
{
    const auto stored = store_.get("krtu:" + opts_.clientId + ":economy:pending:" + owner);
    if (!stored) return Json::object();
    auto parsed = Json::parse(*stored);
    return parsed && parsed->isObject() ? *parsed : Json::object();
}

void Economy::record(const std::string& owner, const std::string& requestId, const std::optional<Json>& value)
{
    std::lock_guard<std::mutex> lock(recordsMutex_);
    auto all = records(owner);
    if (!value) all.erase(requestId);
    else
    {
        all[requestId] = *value;
        while (all.size() > recordsKept)
        {
            const auto& members = all.members();
            auto oldest = std::min_element(members.begin(), members.end(), [](const auto& a, const auto& b) {
                return a.second["startedAt"].isInteger() && (!b.second["startedAt"].isInteger() || a.second["startedAt"].asInt() < b.second["startedAt"].asInt());
            });
            all.erase(oldest->first);
        }
    }
    const auto key = "krtu:" + opts_.clientId + ":economy:pending:" + owner;
    if (all.empty()) store_.remove(key);
    else store_.set(key, all.dump());
}

void Economy::updateRecord(const std::string& owner, const std::string& requestId, const std::function<void(Json&)>& change)
{
    std::lock_guard<std::mutex> lock(recordsMutex_);
    auto all = records(owner);
    auto* found = all.find(requestId);
    if (found == nullptr || !found->isObject()) return;
    change(*found);
    store_.set("krtu:" + opts_.clientId + ":economy:pending:" + owner, all.dump());
}

/// At a Steam player's arrival: every purchase this device started and did not finish is found and the server asked to
/// settle it (Steam approved: it completes; still waiting: it stays). A record without the purchase's id is searched by its
/// request id; an empty answer is no proof the request never arrived, so it is asked again after 5, 15, 45 and 120 seconds
/// and the record is dropped only by an empty answer at least 120 seconds after the first empty one. Then every unfinished
/// purchase the server lists is settled the same way. Nothing is cancelled here.
void Economy::recover()
{
    const auto current = identity_.player();
    if (!current || !opts_.game() || opts_.platform != "STEAM") return;
    const auto owner = current->subject;
    const auto turn = identity_.generation();
    try
    {
        std::set<std::string> settled;
        const auto kept = records(owner);
        for (const auto& entry : kept.members())
            if (entry.second.isObject()) recoverRecord(owner, turn, entry.first, entry.second, settled);
        for (const auto& purchase : list(owner, turn, 20, std::nullopt))
            if (purchaseInProgress(purchase.status) && settled.insert(purchase.id).second) sync(owner, turn, purchase.id);
    }
    catch (const Error&)
    {
        // the next launch tries again
    }
    catch (const Cancelled&)
    {
        // shut down
    }
}

void Economy::recoverRecord(const std::string& owner, int turn, const std::string& requestId, Json value, std::set<std::string>& settled)
{
    auto purchaseId = value.getString("purchaseId");
    for (std::size_t round = 0; !purchaseId; ++round)
    {
        if (round > 0)
        {
            if (round > searchWaitsMs.size()) return;
            opts_.delay(std::chrono::milliseconds(searchWaitsMs[round - 1]), stop_);
        }
        stillOwner(owner, turn);
        const auto found = list(owner, turn, std::nullopt, requestId);
        if (!found.empty())
        {
            purchaseId = found.front().id;
            updateRecord(owner, requestId, [&purchaseId](Json& r) { r["purchaseId"] = *purchaseId; });
            break;
        }
        const auto now = opts_.wallClockMs();
        const auto firstEmpty = value.getInt("firstEmptyAt");
        if (firstEmpty && now >= *firstEmpty && now - *firstEmpty >= emptyForMs)
        {
            record(owner, requestId, std::nullopt);
            return;
        }
        if (!firstEmpty || now < *firstEmpty)
        {
            // The first empty answer, or the clock was set back: the wait starts again from now.
            value["firstEmptyAt"] = now;
            updateRecord(owner, requestId, [now](Json& r) { r["firstEmptyAt"] = now; });
        }
    }
    settled.insert(*purchaseId);
    const auto purchase = sync(owner, turn, *purchaseId);
    if (!purchaseInProgress(purchase.status)) record(owner, requestId, std::nullopt);
}
}  // namespace krtu::detail

namespace krtu
{
namespace
{
Json slotJson(const EconomySlot& slot)
{
    return Json::object({{"index", slot.index}, {"emptyVersion", slot.emptyVersion}, {"state", slot.state}, {"fillable", slot.fillable},
        {"item", detail::textJson(slot.item)}, {"instanceId", detail::textJson(slot.instanceId)}, {"pendingFill", slot.pendingFill}});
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
    Json pending = Json::array();
    for (const auto& p : inventory.pending) pending.push(Json::object({{"instanceId", p.instanceId}, {"item", p.item}}));
    Json wallets = Json::array();
    for (const auto& w : inventory.wallets) wallets.push(walletJson(w));
    Json owned = Json::array();
    for (const auto& o : inventory.owned) owned.push(Json::object({{"item", o.item}, {"scope", detail::textJson(o.scope)}}));
    Json season;
    if (inventory.season)
        season = Json::object({{"key", inventory.season->key}, {"startsAt", inventory.season->startsAt}, {"endsAt", inventory.season->endsAt}, {"salesOpen", inventory.season->salesOpen}});
    return Json::object({{"enabled", inventory.enabled}, {"capacity", inventory.capacity}, {"slots", slots}, {"pending", pending}, {"wallets", wallets},
        {"owned", owned}, {"season", season}, {"purchaseBan", inventory.purchaseBan}, {"serverTime", inventory.serverTime}, {"stale", inventory.stale}});
}

Json toJson(const EconomyCatalog& catalog)
{
    Json products = Json::array();
    for (const auto& p : catalog.products)
    {
        Json contents = Json::array();
        for (const auto& c : p.contents) contents.push(Json::object({{"item", c.item}, {"name", c.name}, {"kind", c.kind}, {"qty", c.qty}}));
        Json price;
        if (p.price)
            price = Json::object({{"currency", p.price->currency}, {"amountMinor", p.price->amountMinor}, {"currencyDecimals", p.price->currencyDecimals}, {"source", p.price->source}});
        products.push(Json::object({{"key", p.key}, {"name", p.name}, {"seasonBound", p.seasonBound}, {"contents", contents}, {"offerId", detail::textJson(p.offerId)},
            {"price", price}, {"available", p.available}, {"unavailable", detail::textJson(p.unavailable)}}));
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
    Json granted;
    if (purchase.granted)
    {
        granted = Json::array();
        for (const auto& g : *purchase.granted)
        {
            Json ids = Json::array();
            for (const auto& id : g.instanceIds) ids.push(id);
            granted.push(Json::object({{"item", g.item}, {"scope", detail::textJson(g.scope)}, {"instanceIds", ids}}));
        }
    }
    return Json::object({{"id", purchase.id}, {"requestId", purchase.requestId}, {"steamOrderId", purchase.steamOrderId}, {"status", purchase.status},
        {"product", purchase.product}, {"name", purchase.name}, {"currency", purchase.currency}, {"amountMinor", purchase.amountMinor},
        {"currencyDecimals", purchase.currencyDecimals}, {"createdAt", purchase.createdAt}, {"failure", detail::textJson(purchase.failure)},
        {"supportUrl", detail::textJson(purchase.supportUrl)}, {"granted", granted}});
}

Json toJson(const PurchaseResult& result)
{
    return Json::object({{"outcome", result.outcome}, {"purchase", result.purchase ? toJson(*result.purchase) : Json()}});
}

Json toJson(const SlotFillResult& result)
{
    return Json::object({{"slot", slotJson(result.slot)}, {"wallet", result.wallet ? walletJson(*result.wallet) : Json()}, {"instanceId", result.instanceId},
        {"replayed", result.replayed}});
}
}  // namespace krtu
