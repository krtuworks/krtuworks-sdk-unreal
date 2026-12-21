#include "MobileStoreProofs.h"

#include "Economy.h"
#include "MobileStoreSupport.h"

namespace krtu::detail
{
using storesupport::noAnswer;
using storesupport::pathOf;

MobileStoreProofs::MobileStoreProofs(const MobileStorePlumbing& plumbing, MobileStoreRecords& records, MobileStoreDuplicates& duplicates, std::function<ServerGrantReceipt(const std::string& grantId)> receipt)
    : MobileStorePlumbing(plumbing), records_(records), duplicates_(duplicates), receipt_(std::move(receipt))
{
}

Purchase MobileStoreProofs::submitProof(const std::string& purchaseId, const StoreProof& proof)
{
    gate();
    const auto owner = player();
    const auto turn = identity_.generation();
    const auto answer = sendProof(owner, turn, purchaseId, proof);
    const bool finished = finishWith(proof, answer);
    duplicates_.tellDuplicate(owner, answer.purchase);
    if (finished) records_.forget(owner, purchaseId);
    if (answer.purchase.status == PurchaseStatus::Completed && granted_) quietly(granted_);
    return answer.purchase;
}

Purchase MobileStoreProofs::sync(const std::string& purchaseId)
{
    gate();
    const auto owner = player();
    const auto turn = identity_.generation();
    const auto settled = syncOnce(owner, turn, purchaseId);
    duplicates_.tellDuplicate(owner, settled.purchase);
    // A purchase the store held for approval completes here: its transaction is sent again and finished with the receipt that answer carries.
    const bool finished = settled.purchase.status != PurchaseStatus::Completed || settleFromStore(owner, turn, settled.purchase);
    if (finished && !purchaseInProgress(settled.purchase.status)) records_.forget(owner, purchaseId);
    return settled.purchase;
}

MobileStoreProofs::Settled MobileStoreProofs::sendProof(const std::string& owner, int turn, const std::string& purchaseId, const StoreProof& proof)
{
    const auto session = sessionId_(true);
    if (!session) throw Error("session_not_open", "A purchase needs an open session; none could be opened.", 422);
    const auto body = Json::object({{"sessionId", *session}, {"proof", proof.wire}});
    // The server answers the same receipt to every send of the same transaction, so a lost answer is sent again.
    for (std::size_t attempt = 0;; ++attempt)
    {
        try
        {
            return settledOf(call(owner, turn, pathOf(purchaseId, "/proof"), "POST", body));
        }
        catch (const Error& err)
        {
            if (!noAnswer(err) || attempt >= proofRetryWaitsMs.size()) throw;
            opts_.delay(std::chrono::milliseconds(proofRetryWaitsMs[attempt]), stop_);
        }
    }
}

bool MobileStoreProofs::finishWith(const StoreProof& proof, const Settled& answer)
{
    // Without a receipt or the server's say-so the store keeps the transaction unfinished and it is sent again.
    if (!answer.grantId && !(answer.finish && bridge_->appFinishes())) return false;
    return finishInStore(proof, answer.grantId.value_or(""));
}

bool MobileStoreProofs::finishInStore(const StoreProof& proof, const std::string& grantId)
{
    try
    {
        bridge_->finish(proof, receipt_(grantId));
        return true;
    }
    catch (const Cancelled&)
    {
        throw;
    }
    catch (const std::exception&)
    {
        // the store keeps the transaction unfinished; the next launch sends it again and finishes it with the same receipt
        return false;
    }
}

std::vector<StoreProof> MobileStoreProofs::unfinished()
{
    try
    {
        return bridge_->listUnfinished();
    }
    catch (const Cancelled&)
    {
        throw;
    }
    catch (const std::exception&)
    {
        return {};
    }
}

bool MobileStoreProofs::settleFromStore(const std::string& owner, int turn, const Purchase& purchase)
{
    if (!purchase.store) return true;
    bool settled = true;
    for (const auto& proof : unfinished())
    {
        if (proof.productId != purchase.store->productId) continue;
        try
        {
            // The server checks that the transaction belongs to this purchase, so a receipt is never used for another one's.
            const auto answer = sendProof(owner, turn, purchase.id, proof);
            settled = finishWith(proof, answer) && settled;
            duplicates_.tellDuplicate(owner, answer.purchase);
        }
        catch (const Error& err)
        {
            if (err.code() == "context_changed") throw;
            settled = false;
        }
    }
    return settled;
}

bool MobileStoreProofs::settleProof(const std::string& owner, int turn, const std::string& purchaseId, const StoreProof& proof, std::set<std::string>& handled)
{
    // The order counts as handled only once the server answered it; a refusal (another order's token, a failed read) leaves the
    // transaction unfinished for the next launch and the order for the sync.
    try
    {
        const auto answer = sendProof(owner, turn, purchaseId, proof);
        handled.insert(purchaseId);
        const bool finished = finishWith(proof, answer);
        duplicates_.tellDuplicate(owner, answer.purchase);
        if (finished) records_.forget(owner, purchaseId);
        if (answer.purchase.status == PurchaseStatus::Completed && granted_) quietly(granted_);
        return true;
    }
    catch (const Error& err)
    {
        if (err.code() == "context_changed") throw;
        return false;
    }
}
}  // namespace krtu::detail
