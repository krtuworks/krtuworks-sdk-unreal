#include "MobileStorePlumbing.h"

#include "Economy.h"
#include "MobileStoreSupport.h"

namespace krtu::detail
{
using storesupport::pathOf;

MobileStorePlumbing::MobileStorePlumbing(const Resolved& opts, Api& api, KeyValueStore& store, Identity& identity, SessionId sessionId,
    std::function<bool(const std::string& module)> moduleOn, std::shared_ptr<IMobileStoreBridge> bridge, std::function<void()> granted,
    const CancelToken& stop)
    : opts_(opts), api_(api), store_(store), identity_(identity), sessionId_(std::move(sessionId)), moduleOn_(std::move(moduleOn)), bridge_(std::move(bridge)),
      granted_(std::move(granted)), stop_(stop)
{
}

bool MobileStorePlumbing::active() const
{
    return opts_.game() && bridge_ != nullptr;
}

void MobileStorePlumbing::gate() const
{
    if (!active()) throw Error("platform_not_supported", "Store purchases need the platform's store and its bridge.", 422);
}

void MobileStorePlumbing::flowGate() const
{
    gate();
    if (!moduleOn_("purchases") || !moduleOn_("sessions")) throw Error("module_disabled", "Purchases are off in this app.", 403);
}

std::string MobileStorePlumbing::player() const
{
    const auto current = identity_.player();
    if (!current) throw Error("signed_out", "No player is signed in.");
    return current->subject;
}

void MobileStorePlumbing::stillOwner(const std::string& owner, int turn) const
{
    const auto current = identity_.player();
    if (!current || current->subject != owner || identity_.generation() != turn)
        throw Error("context_changed", "The player changed while the purchase ran; nothing more was sent.");
}

Answer MobileStorePlumbing::call(const std::string& owner, int turn, const std::string& path, const std::string& method, std::optional<Json> json)
{
    PlayerCall request;
    request.method = method;
    request.json = std::move(json);
    request.owner = owner;
    request.expectGeneration = turn;
    return api_.player(path, request);
}

MobileStorePlumbing::Settled MobileStorePlumbing::settledOf(const Answer& answer) const
{
    const auto& body = answer.body();
    Settled settled;
    settled.purchase = purchaseOf(body["purchase"]);
    if (!settled.purchase.duplicate && body["duplicate"].isObject())
        settled.purchase.duplicate = PurchaseDuplicate{body["duplicate"].getString("action").value_or(""), body["duplicate"].getString("transactionId")};
    const auto grantId = body["receipt"].getString("grantId");
    if (grantId && !grantId->empty()) settled.grantId = grantId;
    settled.finish = body.getBool("finish").value_or(false);
    return settled;
}

Purchase MobileStorePlumbing::fetch(const std::string& owner, int turn, const std::string& purchaseId)
{
    return purchaseOf(call(owner, turn, "/v1/me/economy/purchases/" + urlEncode(purchaseId), "GET").body()["purchase"]);
}

MobileStorePlumbing::Settled MobileStorePlumbing::syncOnce(const std::string& owner, int turn, const std::string& purchaseId)
{
    return settledOf(call(owner, turn, pathOf(purchaseId, "/sync"), "POST", Json::object()));
}
}  // namespace krtu::detail
