#include "MobileStoreRestore.h"

#include "Economy.h"
#include "MobileStoreSupport.h"

namespace krtu::detail
{
using storesupport::transactionKey;
using storesupport::unsettled;

MobileStoreRestore::MobileStoreRestore(const MobileStorePlumbing& plumbing, MobileStoreRecords& records, MobileStoreDuplicates& duplicates, MobileStoreProofs& proofs) : MobileStorePlumbing(plumbing), records_(records), duplicates_(duplicates), proofs_(proofs)
{
}

std::vector<StoreRestoreEntry> MobileStoreRestore::restore()
{
    gate();
    const auto owner = player();
    const auto turn = identity_.generation();
    const auto stillOpen = proofs_.unfinished();
    std::vector<StoreProof> history;
    try
    {
        history = bridge_->listHistory();
    }
    catch (const Cancelled&)
    {
        throw;
    }
    catch (const std::exception&)
    {
        // the store's history is read again by the next restore
    }
    std::vector<StoreProof> all;
    std::set<std::string> seen;
    std::set<std::string> openKeys;
    for (const auto& proof : stillOpen)
    {
        openKeys.insert(transactionKey(proof));
        if (seen.insert(transactionKey(proof)).second) all.push_back(proof);
    }
    for (const auto& proof : history)
        if (seen.insert(transactionKey(proof)).second) all.push_back(proof);
    auto run = restoreProofs(owner, turn, all, openKeys);
    for (const auto index : run.unreached)
    {
        StoreRestoreEntry waiting;
        waiting.index = index;
        waiting.result = "PENDING";
        waiting.reason = run.stoppedBy;
        run.entries.push_back(std::move(waiting));
    }
    return std::move(run.entries);
}

std::optional<StoreRestoreEntry> MobileStoreRestore::recorded(const std::string& owner, const std::string& transaction)
{
    std::lock_guard<std::mutex> lock(recordedMutex_);
    const auto found = recorded_.find(owner + "|" + transaction);
    if (found == recorded_.end()) return std::nullopt;
    return found->second;
}

void MobileStoreRestore::record(const std::string& owner, const std::string& transaction, const StoreRestoreEntry& entry)
{
    std::lock_guard<std::mutex> lock(recordedMutex_);
    recorded_[owner + "|" + transaction] = entry;
}

void MobileStoreRestore::forgetRecorded(const std::string& owner)
{
    std::lock_guard<std::mutex> lock(recordedMutex_);
    const auto prefix = owner + "|";
    for (auto it = recorded_.begin(); it != recorded_.end();) it = it->first.compare(0, prefix.size(), prefix) == 0 ? recorded_.erase(it) : std::next(it);
}

MobileStoreRestore::Run MobileStoreRestore::restoreProofs(const std::string& owner, int turn, const std::vector<StoreProof>& proofs, const std::set<std::string>& unfinishedKeys)
{
    Run run;
    // What an earlier, unfinished restore got the server's final word on is not asked again, unless the store still holds its transaction open.
    std::vector<std::size_t> toSend;
    for (std::size_t i = 0; i < proofs.size(); ++i)
    {
        const auto key = transactionKey(proofs[i]);
        const auto known = unfinishedKeys.count(key) ? std::nullopt : recorded(owner, key);
        if (!known)
        {
            toSend.push_back(i);
            continue;
        }
        auto entry = *known;
        entry.index = static_cast<int>(i);
        run.entries.push_back(std::move(entry));
    }
    for (std::size_t base = 0; base < toSend.size(); base += static_cast<std::size_t>(restorePiece))
    {
        const auto count = (std::min)(toSend.size() - base, static_cast<std::size_t>(restorePiece));
        const auto session = sessionId_(true);
        if (!session) throw Error("session_not_open", "A restore needs an open session; none could be opened.", 422);
        Json sent = Json::array();
        for (std::size_t i = 0; i < count; ++i) sent.push(proofs[toSend[base + i]].wire);
        const auto body = Json::object({{"sessionId", *session}, {"proofs", sent}});
        std::optional<Answer> answer;
        for (int waits = 0; !answer; ++waits)
        {
            try
            {
                answer = call(owner, turn, "/v1/me/economy/store/restore", "POST", body);
            }
            catch (const Error& err)
            {
                if (!unsettled(err)) throw;
                const auto wait = static_cast<std::int64_t>(err.retryAfter().value_or(0.0) * 1000.0);
                // Only the server's limit is waited out; any other failure stops the run here and the rest is asked again by the next one.
                if (err.status() != 429 || waits >= rateWaitsPerPiece || wait <= 0 || wait > longestRateWaitMs)
                {
                    for (std::size_t i = base; i < toSend.size(); ++i) run.unreached.push_back(static_cast<int>(toSend[i]));
                    run.stoppedBy = err.status() == 429 ? "too_many_store_reads" : err.code();
                    return run;
                }
                opts_.delay(std::chrono::milliseconds(wait), stop_);
            }
        }
        for (const auto& item : answer->body()["results"].items())
        {
            if (!item.isObject() || !item["index"].isInteger()) continue;
            const auto at = item["index"].asInt();
            if (at < 0 || static_cast<std::size_t>(at) >= count) continue;
            const auto position = toSend[base + static_cast<std::size_t>(at)];
            StoreRestoreEntry entry;
            entry.index = static_cast<int>(position);
            entry.result = item.getString("result").value_or("");
            entry.purchaseId = item.getString("purchaseId");
            entry.reason = item.getString("reason");
            const auto& proof = proofs[position];
            if ((entry.result == "GRANTED" || entry.result == "ALREADY") && entry.purchaseId && unfinishedKeys.count(transactionKey(proof)))
            {
                // The restore's answer names the purchase; the receipt that finishes the transaction comes from its proof answer.
                try
                {
                    const auto settled = proofs_.sendProof(owner, turn, *entry.purchaseId, proof);
                    proofs_.finishWith(proof, settled);
                    duplicates_.tellDuplicate(owner, settled.purchase);
                    if (settled.purchase.status == PurchaseStatus::Completed && granted_) quietly(granted_);
                }
                catch (const Error& err)
                {
                    if (err.code() == "context_changed") throw;
                }
            }
            else if (item.getBool("finish").value_or(false) && bridge_->appFinishes() && unfinishedKeys.count(transactionKey(proof)))
            {
                proofs_.finishInStore(proof, "");
            }
            if (item.getBool("finish").value_or(false)) record(owner, transactionKey(proof), entry);
            run.entries.push_back(std::move(entry));
        }
    }
    forgetRecorded(owner);
    return run;
}

void MobileStoreRestore::recover()
{
    const auto current = identity_.player();
    if (!current || !active()) return;
    const auto owner = current->subject;
    const auto turn = identity_.generation();
    try
    {
        std::set<std::string> handled;
        std::set<std::string> used;
        const auto kept = records_.records(owner);
        const auto open = proofs_.unfinished();
        // The server pairs each transaction with its order (by the token the order carries); a local guess by product could land a proof on the wrong order.
        std::vector<StoreRestoreEntry> answers;
        if (!open.empty())
        {
            std::set<std::string> openKeys;
            for (const auto& proof : open) openKeys.insert(transactionKey(proof));
            try
            {
                answers = restoreProofs(owner, turn, open, openKeys).entries;
            }
            catch (const Error& err)
            {
                if (err.code() == "context_changed") throw;
                // the next launch tries again
            }
        }
        std::vector<StoreProof> waiting;
        for (const auto& entry : answers)
        {
            if (entry.result != "PENDING") continue;
            const auto& proof = open[static_cast<std::size_t>(entry.index)];
            if (!entry.purchaseId) waiting.push_back(proof);
            else if (used.insert(*entry.purchaseId).second) proofs_.settleProof(owner, turn, *entry.purchaseId, proof, handled);
        }
        // Only a store read that is still pending names no order: the product is the last hint left.
        for (const auto& proof : waiting)
        {
            std::optional<std::string> purchaseId;
            for (const auto& entry : kept.members())
            {
                const auto id = entry.second.getString("purchaseId");
                if (id && entry.second.getString("storeProductId") == std::optional<std::string>(proof.productId) && !used.count(*id))
                {
                    purchaseId = id;
                    break;
                }
            }
            if (!purchaseId) continue;
            used.insert(*purchaseId);
            if (!proofs_.settleProof(owner, turn, *purchaseId, proof, handled)) used.erase(*purchaseId);
        }
        const auto remaining = records_.records(owner);
        for (const auto& entry : remaining.members())
            if (entry.second.isObject()) recoverRecord(owner, turn, entry.first, entry.second, handled);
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

void MobileStoreRestore::recoverRecord(const std::string& owner, int turn, const std::string& requestId, const Json& value, const std::set<std::string>& handled)
{
    auto purchaseId = value.getString("purchaseId");
    if (!purchaseId)
    {
        // The answer that opened the purchase never came: the server's list says whether the request arrived.
        PlayerCall listing;
        listing.owner = owner;
        listing.expectGeneration = turn;
        listing.query = {{"limit", std::string("20")}};
        const auto answer = api_.player("/v1/me/economy/purchases", listing);
        for (const auto& item : answer.body()["purchases"].items())
            if (item.isObject() && item.getString("requestId") == std::optional<std::string>(requestId)) purchaseId = item.getString("id");
        if (!purchaseId)
        {
            const auto startedAt = value.getInt("startedAt");
            const auto now = opts_.wallClockMs();
            if (!startedAt || now < *startedAt || now - *startedAt >= unseenForMs) records_.record(owner, requestId, std::nullopt);
            return;
        }
        records_.updateRecord(owner, requestId, [&purchaseId](Json& r) { r["purchaseId"] = *purchaseId; });
    }
    if (handled.count(*purchaseId)) return;
    const auto settled = syncOnce(owner, turn, *purchaseId);
    duplicates_.tellDuplicate(owner, settled.purchase);
    // A purchase that was opened and never paid (no unfinished transaction at this arrival) is over for this device too.
    if (!purchaseInProgress(settled.purchase.status)) records_.record(owner, requestId, std::nullopt);
}
}  // namespace krtu::detail
