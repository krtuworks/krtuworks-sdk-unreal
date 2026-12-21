#include "ClientImpl.h"

namespace krtu
{
const std::vector<std::string>& Client::orderedChoices()
{
    return detail::EconomyOrdered::choices();
}

const std::vector<std::string>& Client::refundPageEvents()
{
    return detail::EconomyOrdered::pageEvents();
}

std::vector<OrderedOrder> Client::orderedOrders()
{
    return impl_->s.economy.orderedOrders();
}

OrderedChange Client::chooseOrdered(const std::string& id, const std::string& choice)
{
    return impl_->s.economy.chooseOrdered(id, choice);
}

OrderedChange Client::setOrderedRefundConsent(const std::string& id, bool consent)
{
    return impl_->s.economy.setOrderedRefundConsent(id, consent);
}

OrderedOrder Client::reportOrderedRefundPage(const std::string& id, const std::string& event)
{
    return impl_->s.economy.reportOrderedRefundPage(id, event);
}
}  // namespace krtu
