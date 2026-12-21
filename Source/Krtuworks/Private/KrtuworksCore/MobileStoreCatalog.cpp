#include "MobileStoreCatalog.h"

#include "MobileStoreSupport.h"

namespace krtu::detail
{
using storesupport::subscriptionType;

MobileStoreCatalog::MobileStoreCatalog(const MobileStorePlumbing& plumbing) : MobileStorePlumbing(plumbing)
{
}

StoreSku MobileStoreCatalog::skuOf(const CatalogProduct& product)
{
    return StoreSku{product.storeProductId.value_or(""), product.type == subscriptionType, product.storeExtras};
}

std::vector<StoreProduct> MobileStoreCatalog::products(const std::vector<StoreSku>& skus)
{
    gate();
    return bridge_->listProducts(skus);
}

std::string MobileStoreCatalog::storefront()
{
    gate();
    return bridge_->storefront();
}
}  // namespace krtu::detail
