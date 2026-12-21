#include "MobileStoreSupport.h"

#include "Economy.h"

namespace krtu::detail::storesupport
{
bool noAnswer(const Error& err)
{
    return err.status() == 0 && err.code() != "context_changed";
}

bool unsettled(const Error& err)
{
    if (err.code() == "context_changed") return false;
    return err.waitsForLater() || err.code().rfind("http_", 0) == 0;
}

std::string pathOf(const std::string& purchaseId, const char* action)
{
    return "/v1/me/economy/purchases/" + urlEncode(purchaseId) + action;
}

std::string transactionKey(const StoreProof& proof)
{
    return proof.store + ":" + proof.transactionId;
}

bool purchaseWaitsOnStore(const std::string& status)
{
    return status == PurchaseStatus::AwaitingStore;
}
}  // namespace krtu::detail::storesupport
