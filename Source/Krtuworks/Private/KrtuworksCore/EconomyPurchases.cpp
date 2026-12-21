#include "EconomyPurchases.h"

#include "EconomyParse.h"

namespace krtu::detail
{
namespace
{
Purchase purchaseIn(const Answer& answer)
{
    return purchaseOf(answer.body()["purchase"]);
}

bool hasNoAnswer(const Error& err)
{
    return err.status() == 0 && err.code() != "context_changed";
}

/// The purchase a `503` with the platform's unavailable code names (the server opened it, the platform could not be reached).
std::optional<std::string> purchaseIdIn(const Error& err, const std::string& unavailableCode)
{
    return !unavailableCode.empty() && err.code() == unavailableCode ? err.details().getString("purchaseId") : std::nullopt;
}

std::string purchasePath(const std::string& purchaseId, const char* action)
{
    return "/v1/me/economy/purchases/" + urlEncode(purchaseId) + action;
}
}  // namespace

EconomyPurchases::EconomyPurchases(const Resolved& opts, const CancelToken& stop, const EconomyCalls& calls, EconomyRecords& records, SessionId sessionId,
    std::function<bool(const std::string& module)> moduleOn, PlatformPurchases* platform, std::function<EconomyInventory()> readInventory)
    : opts_(opts), stop_(stop), calls_(calls), records_(records), sessionId_(std::move(sessionId)), moduleOn_(std::move(moduleOn)), platform_(platform),
      readInventory_(std::move(readInventory))
{
}

// ── The calls ───────────────────────────────────────────────────────────

void EconomyPurchases::gate() const
{
    if (!moduleOn_("purchases") || !moduleOn_("sessions")) throw Error("module_disabled", "Purchases are off in this app.", 403);
}

Purchase EconomyPurchases::byId(const std::string& id)
{
    return purchaseIn(calls_.call(calls_.player(), std::nullopt, "/v1/me/economy/purchases/" + urlEncode(id)));
}

std::vector<Purchase> EconomyPurchases::latest(int limit)
{
    return list(calls_.player(), std::nullopt, limit, std::nullopt);
}

std::vector<Purchase> EconomyPurchases::list(const std::string& owner, std::optional<int> turn, std::optional<int> limit, const std::optional<std::string>& requestId)
{
    const auto answer = calls_.call(owner, turn, "/v1/me/economy/purchases", "GET", std::nullopt,
        {{"limit", limit ? std::optional<std::string>(std::to_string(*limit)) : std::nullopt}, {"requestId", requestId}});
    std::vector<Purchase> out;
    for (const auto& item : answer.body()["purchases"].items())
        if (item.isObject()) out.push_back(purchaseOf(item));
    return out;
}

Purchase EconomyPurchases::startFor(const std::string& productKey, const std::string& offerId, const std::string& requestId, const std::optional<std::string>& language)
{
    gate();
    return start(calls_.player(), std::nullopt, productKey, offerId, requestId, language);
}

Purchase EconomyPurchases::start(const std::string& owner, std::optional<int> turn, const std::string& productKey, const std::string& offerId, const std::string& requestId,
    const std::optional<std::string>& language)
{
    const auto session = sessionId_(true);
    if (!session) throw Error("session_not_open", "A purchase needs an open session; none could be opened.", 422);
    auto body = Json::object({{"productKey", productKey}, {"offerId", offerId}, {"requestId", requestId}, {"sessionId", *session}});
    if (language) body["language"] = *language;
    return purchaseIn(calls_.call(owner, turn, "/v1/me/economy/purchases", "POST", std::move(body)));
}

Purchase EconomyPurchases::sendAuthorization(const std::string& purchaseId, const std::string& steamOrderId, bool authorized)
{
    return purchaseIn(calls_.call(calls_.player(), std::nullopt, purchasePath(purchaseId, "/authorization"), "POST",
        Json::object({{"steamOrderId", steamOrderId}, {"authorized", authorized}})));
}

Purchase EconomyPurchases::syncFor(const std::string& purchaseId)
{
    return sync(calls_.player(), std::nullopt, purchaseId);
}

Purchase EconomyPurchases::sync(const std::string& owner, std::optional<int> turn, const std::string& purchaseId)
{
    return purchaseIn(calls_.call(owner, turn, purchasePath(purchaseId, "/sync"), "POST", Json::object()));
}

Purchase EconomyPurchases::cancelFor(const std::string& purchaseId)
{
    return cancel(calls_.player(), std::nullopt, purchaseId);
}

Purchase EconomyPurchases::cancel(const std::string& owner, std::optional<int> turn, const std::string& purchaseId)
{
    return purchaseIn(calls_.call(owner, turn, purchasePath(purchaseId, "/cancel"), "POST", Json::object()));
}

// ── The flow ────────────────────────────────────────────────────────────

bool EconomyPurchases::claimFlow(const std::string& owner)
{
    std::lock_guard<std::mutex> lock(flowingMutex_);
    return flowing_.insert(owner).second;
}

void EconomyPurchases::releaseFlow(const std::string& owner)
{
    std::lock_guard<std::mutex> lock(flowingMutex_);
    flowing_.erase(owner);
}

PurchaseResult EconomyPurchases::flowOf(const std::string& productKey, const std::string& offerId, const std::optional<std::string>& language)
{
    const auto traits = opts_.traits();
    if (!opts_.game() || traits.sale != PlatformSale::Overlay || platform_ == nullptr || !platform_->canSell())
        throw Error("platform_not_supported", "Real-money purchases need the platform's store or its overlay and the platform services.", 422);
    gate();
    const auto owner = calls_.player();
    const auto turn = calls_.generation();
    if (!claimFlow(owner)) throw Error("purchase_in_progress", "A purchase of this player is still running on this device.", 409);
    struct Release
    {
        EconomyPurchases& purchases;
        const std::string& owner;
        ~Release() { purchases.releaseFlow(owner); }
    } release{*this, owner};
    return run(owner, turn, productKey, offerId, language);
}

std::optional<Purchase> EconomyPurchases::open(const std::string& owner, int turn, const std::string& requestId, const std::string& productKey, const std::string& offerId,
    const std::optional<std::string>& language, bool& askSteam)
{
    const auto ticket = opts_.traits().ticket;
    const std::string unavailableCode = ticket ? ticket->unavailableCode : std::string();
    try
    {
        return start(owner, turn, productKey, offerId, requestId, language);
    }
    catch (const Error& err)
    {
        if (err.code() == "context_changed") throw;  // the request may have reached the server: the record stays for the next launch
        const auto named = purchaseIdIn(err, unavailableCode);
        if (!hasNoAnswer(err) && !named)
        {
            records_.put(owner, requestId, std::nullopt);
            const auto older = err.code() == "purchase_in_progress" ? err.details().getString("purchaseId") : std::nullopt;
            // The player started a new purchase while an older one is open: the server cancels it unless Steam saw it approved.
            if (older) quietly([this, &owner, turn, &older] { cancel(owner, turn, *older); });
            throw;
        }
        // The purchase may exist (Steam could not be reached, or the answer was lost): the same request id finds it.
        if (named) records_.update(owner, requestId, [&named](Json& r) { r["purchaseId"] = *named; });
    }
    try
    {
        auto opened = start(owner, turn, productKey, offerId, requestId, language);
        askSteam = true;
        return opened;
    }
    catch (const Error& again)
    {
        const auto id = purchaseIdIn(again, unavailableCode);
        if (!hasNoAnswer(again) && !id) throw;
        if (id) records_.update(owner, requestId, [&id](Json& r) { r["purchaseId"] = *id; });
        return std::nullopt;
    }
}

PurchaseResult EconomyPurchases::run(const std::string& owner, int turn, const std::string& productKey, const std::string& offerId, const std::optional<std::string>& language)
{
    const auto requestId = uuidV7();
    records_.put(owner, requestId,
        Json::object({{"productKey", productKey}, {"offerId", offerId}, {"startedAt", opts_.wallClockMs()}, {"purchaseId", Json()}, {"firstEmptyAt", Json()}}));
    bool askSteam = false;
    const auto opened = open(owner, turn, requestId, productKey, offerId, language, askSteam);
    if (!opened) return PurchaseResult{PurchaseStatus::Pending, std::nullopt};
    auto purchase = *opened;
    records_.update(owner, requestId, [&purchase](Json& r) { r["purchaseId"] = purchase.id; });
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
    return await(owner, turn, requestId, purchase);
}

PurchaseResult EconomyPurchases::await(const std::string& owner, int turn, const std::string& requestId, Purchase purchase)
{
    calls_.stillOwner(owner, turn);
    const auto authorized = platform_->waitAuthorization(purchase.steamOrderId, authorizationWait, stop_);
    calls_.stillOwner(owner, turn);
    if (!authorized) return PurchaseResult{PurchaseStatus::Pending, purchase};
    const auto answered = sendAuthorizationOnceMore(owner, turn, purchase, *authorized);
    if (!answered) return PurchaseResult{PurchaseStatus::Pending, std::nullopt};
    purchase = *answered;
    const auto until = opts_.wallClockMs() + pollFor.count();
    while (purchaseInProgress(purchase.status) && opts_.wallClockMs() < until)
    {
        opts_.delay(pollEvery, stop_);
        calls_.stillOwner(owner, turn);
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

std::optional<Purchase> EconomyPurchases::sendAuthorizationOnceMore(const std::string& owner, int turn, const Purchase& purchase, bool authorized)
{
    const auto body = Json::object({{"steamOrderId", purchase.steamOrderId}, {"authorized", authorized}});
    for (int attempt = 0; attempt < 2; ++attempt)
    {
        try
        {
            return purchaseIn(calls_.call(owner, turn, purchasePath(purchase.id, "/authorization"), "POST", body));
        }
        catch (const Error& err)
        {
            if (!hasNoAnswer(err)) throw;
        }
    }
    return std::nullopt;
}

PurchaseResult EconomyPurchases::finish(const std::string& owner, const std::string& requestId, const Purchase& purchase)
{
    records_.put(owner, requestId, std::nullopt);
    if (purchase.status == PurchaseStatus::Completed && calls_.isPlaying(owner)) quietly([this] { readInventory_(); });
    return PurchaseResult{purchase.status, purchase};
}
}  // namespace krtu::detail
