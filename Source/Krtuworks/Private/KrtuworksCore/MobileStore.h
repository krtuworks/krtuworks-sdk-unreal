#pragma once

#include <chrono>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "Api.h"
#include "OwnerData.h"
#include "MobileStoreCatalog.h"
#include "MobileStoreDuplicates.h"
#include "MobileStorePlumbing.h"
#include "MobileStoreProofs.h"
#include "MobileStorePurchase.h"
#include "MobileStoreRecords.h"
#include "MobileStoreRestore.h"

namespace krtu::detail
{
/// The real-money purchase on a phone (App Store, Google Play), the C++ twin of the Unity package's mobile store: the server
/// opens the purchase and gives the per-order account token, the phone's store takes the payment, the transaction goes to the
/// server, and ONLY the server's grant receipt lets the bridge finish the store transaction. A transaction that never got its
/// receipt stays unfinished in the store and is sent again at every launch (the server answers the same receipt), so a paid
/// purchase is never lost and never finished without a grant. Every call is synchronous and made from the SDK's threads.
class MobileStore : public OwnerData
{
public:
    /// Purchases need a player, so nothing is kept for the anonymous owner. A merged account's records stay as they are.
    void adoptAnonymous(const std::string&) override {}
    void merged(const std::string&, const std::string&) override {}
    void deleted(const std::string& owner) override;

    using SessionId = MobileStorePlumbing::SessionId;

    MobileStore(const Resolved& opts, Api& api, KeyValueStore& store, Identity& identity, SessionId sessionId,
        std::function<bool(const std::string& module)> moduleOn, std::shared_ptr<IMobileStoreBridge> bridge, std::function<void()> granted,
        const CancelToken& stop);

    static StoreSku skuOf(const CatalogProduct& product);
    /// The server's grant receipt for `grantId`: made here and nowhere else (the receipt's constructor is private to this class).
    static ServerGrantReceipt grantReceipt(const std::string& grantId);

    bool active() const;
    void gate() const;

    PurchaseResult purchase(const std::string& productKey, const std::string& offerId, const std::optional<std::string>& language);
    Purchase submitProof(const std::string& purchaseId, const StoreProof& proof);
    Purchase sync(const std::string& purchaseId);
    std::vector<StoreRestoreEntry> restore();
    Purchase beginRefundRequest(const std::string& purchaseId);
    std::vector<StoreProduct> products(const std::vector<StoreSku>& skus);
    std::string storefront();
    void setDuplicateHandler(std::function<void(const std::string& owner, const Purchase&)> handler);
    void recover();

private:
    MobileStorePlumbing plumbing_;
    MobileStoreRecords records_;
    MobileStoreDuplicates duplicates_;
    MobileStoreProofs proofs_;
    MobileStorePurchase purchases_;
    MobileStoreRestore restoring_;
    MobileStoreCatalog catalog_;
};
}  // namespace krtu::detail
