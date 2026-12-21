#pragma once

#include <string>
#include <vector>

#include "EconomyCalls.h"
#include "KrtuworksCore/EconomyOrderedModel.h"

namespace krtu::detail
{
/// The player's ordered orders: the list, the choice, the refund consent and the records of the store's refund page.
class EconomyOrdered
{
public:
    explicit EconomyOrdered(const EconomyCalls& calls) : calls_(calls) {}

    /// Every choice the server accepts, and every page event it accepts: a value outside them is refused here, nothing is sent.
    static const std::vector<std::string>& choices();
    static const std::vector<std::string>& pageEvents();
    static OrderedOrder orderOf(const Json& raw);

    std::vector<OrderedOrder> list();
    OrderedChange choose(const std::string& id, const std::string& choice);
    OrderedChange setRefundConsent(const std::string& id, bool consent);
    OrderedOrder reportRefundPage(const std::string& id, const std::string& event);

private:
    const EconomyCalls& calls_;
};
}  // namespace krtu::detail
