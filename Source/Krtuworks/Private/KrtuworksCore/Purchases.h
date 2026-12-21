#pragma once

#include <optional>
#include <string>
#include <vector>

#include "Economy.h"
#include "MobileStore.h"

namespace krtu::detail
{
/// Which way a purchase goes: a phone's store when the build has one (the app's bridge), the economy's own flow
/// otherwise (Steam's overlay). No state and no lock of its own; the two it routes to keep theirs.
class Purchases
{
public:
    Purchases(Economy& economy, MobileStore& mobileStore);

    PurchaseResult purchase(const std::string& productKey, const std::string& offerId, const std::optional<std::string>& language);
    Purchase sync(const std::string& purchaseId);
    /// The catalog's products the phone's store sells, as the store knows them.
    std::vector<StoreProduct> storeProducts();

private:
    Economy& economy_;
    MobileStore& mobileStore_;
};
}  // namespace krtu::detail
