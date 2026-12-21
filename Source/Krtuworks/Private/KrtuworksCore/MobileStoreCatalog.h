#pragma once

#include <string>
#include <vector>

#include "MobileStorePlumbing.h"

namespace krtu::detail
{
/// What the phone's store sells: its products and its storefront.
class MobileStoreCatalog : public MobileStorePlumbing
{
public:
    explicit MobileStoreCatalog(const MobileStorePlumbing& plumbing);

    /// The store's view of a catalog product: a subscription is queried and bought as one, with the store's own extras of the product the server gave.
    static StoreSku skuOf(const CatalogProduct& product);
    std::vector<StoreProduct> products(const std::vector<StoreSku>& skus);
    std::string storefront();
};
}  // namespace krtu::detail
