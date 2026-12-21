#include "MobileStoreDuplicates.h"

namespace krtu::detail
{
void MobileStoreDuplicates::setDuplicateHandler(std::function<void(const std::string&, const Purchase&)> handler)
{
    std::lock_guard<std::mutex> lock(handlerMutex_);
    duplicate_ = std::move(handler);
}

void MobileStoreDuplicates::tellDuplicate(const std::string& owner, const Purchase& purchase)
{
    if (!purchase.duplicate || purchase.duplicate->action != "REQUEST_REFUND") return;
    std::function<void(const std::string&, const Purchase&)> handler;
    {
        std::lock_guard<std::mutex> lock(handlerMutex_);
        if (!duplicate_ || !told_.insert(owner + ":" + purchase.id).second) return;
        handler = duplicate_;
    }
    handler(owner, purchase);
}
}  // namespace krtu::detail
