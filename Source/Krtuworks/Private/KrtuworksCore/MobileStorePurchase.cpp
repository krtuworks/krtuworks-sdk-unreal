#include "MobileStorePurchase.h"

#include "Economy.h"
#include "MobileStoreSupport.h"

namespace krtu::detail
{
using storesupport::noAnswer;
using storesupport::pathOf;
using storesupport::purchaseWaitsOnStore;
using storesupport::unsettled;

MobileStorePurchase::MobileStorePurchase(const MobileStorePlumbing& plumbing, MobileStoreRecords& records, MobileStoreDuplicates& duplicates, MobileStoreProofs& proofs) : MobileStorePlumbing(plumbing), records_(records), duplicates_(duplicates), proofs_(proofs)
{
}

PurchaseResult MobileStorePurchase::purchase(const std::string& productKey, const std::string& offerId, const std::optional<std::string>& language)
{
    flowGate();
    const auto owner = player();
    const auto turn = identity_.generation();
    {
        std::lock_guard<std::mutex> lock(flowingMutex_);
        if (!flowing_.insert(owner).second) throw Error("purchase_in_progress", "A purchase of this player is still running on this device.", 409);
    }
    struct Release
    {
        MobileStorePurchase& store;
        const std::string& owner;
        ~Release()
        {
            std::lock_guard<std::mutex> lock(store.flowingMutex_);
            store.flowing_.erase(owner);
        }
    } release{*this, owner};
    return flow(owner, turn, productKey, offerId, language);
}

std::optional<Purchase> MobileStorePurchase::open(const std::string& owner, int turn, const std::string& requestId, const std::string& productKey, const std::string& offerId,
    const std::optional<std::string>& language)
{
    // One repeat of the same request after a lost answer: the server answers the same purchase.
    for (int attempt = 0; attempt < 2; ++attempt)
    {
        try
        {
            const auto session = sessionId_(true);
            if (!session) throw Error("session_not_open", "A purchase needs an open session; none could be opened.", 422);
            auto body = Json::object({{"productKey", productKey}, {"offerId", offerId}, {"requestId", requestId}, {"sessionId", *session}});
            if (language) body["language"] = *language;
            return purchaseOf(call(owner, turn, "/v1/me/economy/purchases", "POST", std::move(body)).body()["purchase"]);
        }
        catch (const Error& err)
        {
            if (err.code() == "context_changed") throw;
            if (noAnswer(err)) continue;
            if (err.code() == "purchase_in_progress")
            {
                // A purchase of this product that the store never completed (the player closed the store's sheet): it goes on.
                const auto id = err.details().getString("purchaseId");
                if (id)
                {
                    auto older = fetch(owner, turn, *id);
                    if (older.product == productKey) return older;
                }
            }
            throw;
        }
    }
    return std::nullopt;
}

StoreSku MobileStorePurchase::skuFor(const PurchaseStore& named)
{
    // The order alone decides: the product and the store's own extras of the order; the catalog is not read again.
    return StoreSku{named.productId, false, named.extras};
}

PurchaseResult MobileStorePurchase::flow(const std::string& owner, int turn, const std::string& productKey, const std::string& offerId, const std::optional<std::string>& language)
{
    auto requestId = uuidV7();
    records_.record(owner, requestId, Json::object({{"productKey", productKey}, {"offerId", offerId}, {"startedAt", opts_.wallClockMs()}, {"purchaseId", Json()}, {"storeProductId", Json()}}));
    std::optional<Purchase> opened;
    try
    {
        opened = open(owner, turn, requestId, productKey, offerId, language);
    }
    catch (const Error& err)
    {
        if (err.code() != "context_changed") records_.record(owner, requestId, std::nullopt);  // the request may have reached the server in that case: the record stays
        throw;
    }
    if (!opened) return PurchaseResult{PurchaseStatus::Pending, std::nullopt};
    auto purchase = *opened;
    if (!purchase.requestId.empty() && purchase.requestId != requestId)
    {
        // The purchase that goes on was opened by an earlier request: it is the one the record names.
        records_.record(owner, requestId, std::nullopt);
        requestId = purchase.requestId;
        records_.record(owner, requestId,
            Json::object({{"productKey", productKey}, {"offerId", offerId}, {"startedAt", opts_.wallClockMs()}, {"purchaseId", Json()}, {"storeProductId", Json()}}));
    }
    records_.updateRecord(owner, requestId, [&purchase](Json& r) {
        r["purchaseId"] = purchase.id;
        r["storeProductId"] = purchase.store ? Json(purchase.store->productId) : Json();
    });
    if (purchaseFinal(purchase.status)) return end(owner, requestId, purchase, true);
    if (!purchaseWaitsOnStore(purchase.status)) return follow(owner, turn, requestId, purchase, std::nullopt, true);
    if (!purchase.store) throw Error("purchase_invalid", "The server named no store product for this purchase.", 502);

    stillOwner(owner, turn);
    StorePurchase bought;
    try
    {
        bought = bridge_->purchase(skuFor(*purchase.store), purchase.store->accountToken);
    }
    catch (const Cancelled&)
    {
        throw;
    }
    catch (const std::exception& err)
    {
        bought = StorePurchase{StorePurchaseKind::Failed, std::nullopt, err.what(), std::nullopt};
    }
    // A player who changed meanwhile ends it here: a paid transaction stays unfinished in the store and the next launch sends it.
    stillOwner(owner, turn);
    switch (bought.kind)
    {
    case StorePurchaseKind::Cancelled:
        // Nothing was paid and nothing is sent: the opened purchase goes stale on the server.
        records_.record(owner, requestId, std::nullopt);
        return PurchaseResult{PurchaseStatus::Canceled, purchase};
    case StorePurchaseKind::Failed:
        records_.record(owner, requestId, std::nullopt);
        if (bought.code && !bought.code->empty()) throw Error(*bought.code, bought.reason, 409);
        return PurchaseResult{PurchaseStatus::Failed, purchase};
    case StorePurchaseKind::Pending:
        return PurchaseResult{PurchaseStatus::AwaitingApproval, purchase};
    case StorePurchaseKind::Purchased:
        break;
    }
    // A paid transaction without its proof cannot be sent: the store lists it unfinished and the next launch settles it.
    if (!bought.proof) return PurchaseResult{PurchaseStatus::Pending, purchase};
    Settled answer;
    try
    {
        answer = proofs_.sendProof(owner, turn, purchase.id, *bought.proof);
    }
    catch (const Error& err)
    {
        // The store has charged: only the server's definite refusal is an error; any other answer leaves the transaction unfinished for the next launch.
        if (unsettled(err)) return PurchaseResult{PurchaseStatus::Pending, purchase};
        throw;
    }
    const bool finished = proofs_.finishWith(*bought.proof, answer);
    duplicates_.tellDuplicate(owner, answer.purchase);
    if (purchaseInProgress(answer.purchase.status)) return follow(owner, turn, requestId, answer.purchase, bought.proof, finished);
    return end(owner, requestId, answer.purchase, finished);
}

PurchaseResult MobileStorePurchase::follow(const std::string& owner, int turn, const std::string& requestId, Purchase purchase, const std::optional<StoreProof>& proof, bool finished)
{
    const auto until = opts_.wallClockMs() + pollFor.count();
    while (purchaseInProgress(purchase.status) && opts_.wallClockMs() < until)
    {
        opts_.delay(pollEvery, stop_);
        stillOwner(owner, turn);
        try
        {
            const auto settled = syncOnce(owner, turn, purchase.id);
            purchase = settled.purchase;
            if (proof) finished = proofs_.finishWith(*proof, settled) || finished;
            else if (purchase.status == PurchaseStatus::Completed) finished = proofs_.settleFromStore(owner, turn, purchase);
            duplicates_.tellDuplicate(owner, purchase);
        }
        catch (const Error& err)
        {
            if (!unsettled(err)) throw;
        }
    }
    if (purchaseFinal(purchase.status)) return end(owner, requestId, purchase, finished);
    return PurchaseResult{purchase.status == PurchaseStatus::AwaitingApproval ? PurchaseStatus::AwaitingApproval : PurchaseStatus::Pending, purchase};
}

PurchaseResult MobileStorePurchase::end(const std::string& owner, const std::string& requestId, const Purchase& purchase, bool finished)
{
    if (finished) records_.record(owner, requestId, std::nullopt);
    const auto current = identity_.player();
    if (purchase.status == PurchaseStatus::Completed && current && current->subject == owner && granted_) quietly(granted_);
    return PurchaseResult{purchase.status, purchase};
}

Purchase MobileStorePurchase::beginRefundRequest(const std::string& purchaseId)
{
    gate();
    const auto owner = player();
    const auto turn = identity_.generation();
    const auto current = fetch(owner, turn, purchaseId);
    if (!current.duplicate || current.duplicate->action != "REQUEST_REFUND" || !current.duplicate->transactionId)
        throw Error("refund_request_not_open", "This purchase has no refund request to open.", 409);
    StoreRefundStatus status;
    try
    {
        status = bridge_->beginRefundRequest(*current.duplicate->transactionId);
    }
    catch (const Cancelled&)
    {
        throw;
    }
    catch (const std::exception& err)
    {
        throw Error("refund_unavailable", std::string("The store could not open the refund request: ") + err.what());
    }
    // A sheet the player closed (or that never answered) asked the store for nothing: the card stays as it was and the player can try again.
    if (status != StoreRefundStatus::Success) return current;
    const auto session = sessionId_(true);
    if (!session) throw Error("session_not_open", "A refund request needs an open session; none could be opened.", 422);
    const auto answer = call(owner, turn, pathOf(purchaseId, "/duplicate/requested"), "POST", Json::object({{"sessionId", *session}}));
    return answer.body()["purchase"].isObject() ? purchaseOf(answer.body()["purchase"]) : current;
}
}  // namespace krtu::detail
