#pragma once

#include <chrono>
#include <mutex>
#include <set>

#include "MobileStoreDuplicates.h"
#include "MobileStoreProofs.h"
#include "MobileStorePlumbing.h"
#include "MobileStoreRecords.h"

namespace krtu::detail
{
/// One purchase from the server's order to the finished store transaction.
class MobileStorePurchase : public MobileStorePlumbing
{
public:
    MobileStorePurchase(const MobileStorePlumbing& plumbing, MobileStoreRecords& records, MobileStoreDuplicates& duplicates, MobileStoreProofs& proofs);

    /// The whole purchase: opens it, buys in the store, sends the transaction, finishes it with the receipt. Ends with a final
    /// status, `AWAITING_APPROVAL` (the store waits for someone's approval: the transaction comes back later), or `PENDING`
    /// (not known yet: the next launch settles it). A purchase the player cancels in the store ends `CANCELED` and sends
    /// nothing to the server.
    PurchaseResult purchase(const std::string& productKey, const std::string& offerId, const std::optional<std::string>& language);
    /// The player asked to get the money back for a purchase sold twice: opens the store's refund request and tells the server.
    Purchase beginRefundRequest(const std::string& purchaseId);

    std::chrono::milliseconds pollEvery{2000};
    std::chrono::milliseconds pollFor{60000};

private:
    /// Opens the purchase on the server; nothing when no answer came (the request may have arrived: the record stays).
    std::optional<Purchase> open(const std::string& owner, int turn, const std::string& requestId, const std::string& productKey, const std::string& offerId,
        const std::optional<std::string>& language);
    /// The sku the purchase opens in the store, from the order alone: a Play order that names an offer is a subscription bought with that offer.
    static StoreSku skuFor(const PurchaseStore& named);
    PurchaseResult follow(const std::string& owner, int turn, const std::string& requestId, Purchase purchase, const std::optional<StoreProof>& proof, bool finished);
    PurchaseResult flow(const std::string& owner, int turn, const std::string& productKey, const std::string& offerId, const std::optional<std::string>& language);
    /// The purchase is over; its record goes once its store transaction is finished (a transaction without its receipt keeps it, so the next launch sends it again).
    PurchaseResult end(const std::string& owner, const std::string& requestId, const Purchase& purchase, bool finished);

    MobileStoreRecords& records_;
    MobileStoreDuplicates& duplicates_;
    MobileStoreProofs& proofs_;
    std::mutex flowingMutex_;
    std::set<std::string> flowing_;
};
}  // namespace krtu::detail
