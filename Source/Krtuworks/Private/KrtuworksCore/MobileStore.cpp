#include "MobileStore.h"

namespace krtu::detail
{
MobileStore::MobileStore(const Resolved& opts, Api& api, KeyValueStore& store, Identity& identity, SessionId sessionId,
    std::function<bool(const std::string& module)> moduleOn, std::shared_ptr<IMobileStoreBridge> bridge, std::function<void()> granted,
    const CancelToken& stop)
    : plumbing_(opts, api, store, identity, std::move(sessionId), std::move(moduleOn), std::move(bridge), std::move(granted), stop),
      records_(plumbing_),
      proofs_(plumbing_, records_, duplicates_, [](const std::string& grantId) { return grantReceipt(grantId); }),
      purchases_(plumbing_, records_, duplicates_, proofs_),
      restoring_(plumbing_, records_, duplicates_, proofs_),
      catalog_(plumbing_)
{
}

ServerGrantReceipt MobileStore::grantReceipt(const std::string& grantId)
{
    return ServerGrantReceipt(grantId);
}

StoreSku MobileStore::skuOf(const CatalogProduct& product)
{
    return MobileStoreCatalog::skuOf(product);
}

bool MobileStore::active() const
{
    return plumbing_.active();
}

void MobileStore::gate() const
{
    plumbing_.gate();
}

PurchaseResult MobileStore::purchase(const std::string& productKey, const std::string& offerId, const std::optional<std::string>& language)
{
    return purchases_.purchase(productKey, offerId, language);
}

Purchase MobileStore::submitProof(const std::string& purchaseId, const StoreProof& proof)
{
    return proofs_.submitProof(purchaseId, proof);
}

Purchase MobileStore::sync(const std::string& purchaseId)
{
    return proofs_.sync(purchaseId);
}

std::vector<StoreRestoreEntry> MobileStore::restore()
{
    return restoring_.restore();
}

Purchase MobileStore::beginRefundRequest(const std::string& purchaseId)
{
    return purchases_.beginRefundRequest(purchaseId);
}

std::vector<StoreProduct> MobileStore::products(const std::vector<StoreSku>& skus)
{
    return catalog_.products(skus);
}

std::string MobileStore::storefront()
{
    return catalog_.storefront();
}

void MobileStore::setDuplicateHandler(std::function<void(const std::string& owner, const Purchase&)> handler)
{
    duplicates_.setDuplicateHandler(std::move(handler));
}

void MobileStore::deleted(const std::string& owner)
{
    records_.dropOwner(owner);
}

void MobileStore::recover()
{
    restoring_.recover();
}
}  // namespace krtu::detail
