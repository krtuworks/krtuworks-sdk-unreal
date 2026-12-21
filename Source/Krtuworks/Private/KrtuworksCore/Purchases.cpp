#include "Purchases.h"

namespace krtu::detail
{
Purchases::Purchases(Economy& economy, MobileStore& mobileStore) : economy_(economy), mobileStore_(mobileStore)
{
}

PurchaseResult Purchases::purchase(const std::string& productKey, const std::string& offerId, const std::optional<std::string>& language)
{
    if (mobileStore_.active()) return mobileStore_.purchase(productKey, offerId, language);
    return economy_.purchase(productKey, offerId, language);
}

Purchase Purchases::sync(const std::string& purchaseId)
{
    if (mobileStore_.active()) return mobileStore_.sync(purchaseId);
    return economy_.syncPurchase(purchaseId);
}

std::vector<StoreProduct> Purchases::storeProducts()
{
    mobileStore_.gate();
    std::vector<StoreSku> skus;
    for (const auto& product : economy_.catalog().products)
        if (product.storeProductId) skus.push_back(MobileStore::skuOf(product));
    return mobileStore_.products(skus);
}
}  // namespace krtu::detail
