#include "EconomyOrdered.h"

#include <algorithm>
#include <stdexcept>

#include "EconomyParse.h"

namespace krtu::detail
{
using eco::text;
using eco::textOrNothing;

namespace
{
constexpr const char* base = "/v1/me/economy/ordered";

std::string orderedPathOf(const std::string& id, const char* step)
{
    return std::string(base) + "/" + urlEncode(id) + "/" + step;
}

const std::string& oneOf(const char* what, const std::vector<std::string>& allowed, const std::string& value)
{
    if (std::find(allowed.begin(), allowed.end(), value) != allowed.end()) return value;
    std::string names;
    for (const auto& a : allowed) names += (names.empty() ? "" : ", ") + a;
    throw std::invalid_argument(std::string(what) + " is one of " + names);
}

OrderedOrder preparationOf(const Json& answer)
{
    return EconomyOrdered::orderOf(answer["preparation"]);
}

OrderedChange changeOf(const Json& answer)
{
    OrderedChange change;
    change.changed = answer["changed"].isBool() && answer["changed"].asBool();
    change.order = preparationOf(answer);
    return change;
}
}  // namespace

const std::vector<std::string>& EconomyOrdered::choices()
{
    static const std::vector<std::string> choiceList{"WAIT", "REFUND"};
    return choiceList;
}

const std::vector<std::string>& EconomyOrdered::pageEvents()
{
    static const std::vector<std::string> eventList{"OPENED", "SUBMITTED", "CANCELED"};
    return eventList;
}

OrderedOrder EconomyOrdered::orderOf(const Json& raw)
{
    OrderedOrder order;
    order.id = text(raw["id"]);
    order.purchaseId = text(raw["purchaseId"]);
    order.appId = textOrNothing(raw["appId"]);
    order.environment = textOrNothing(raw["environment"]);
    order.productKey = text(raw["productKey"]);
    order.payment = text(raw["payment"]);
    order.right = text(raw["right"]);
    order.preparation = text(raw["preparation"]);
    order.stage = textOrNothing(raw["stage"]);
    order.publish = text(raw["publish"]);
    order.readyOn = textOrNothing(raw["readyOn"]);
    order.estimatedReady = textOrNothing(raw["estimatedReady"]);
    order.choice = textOrNothing(raw["choice"]);
    if (raw["choices"].isArray())
        for (const auto& c : raw["choices"].items())
            if (c.isString()) order.choices.push_back(c.asString());
    if (raw["refundPage"].isObject()) order.refundPage = OrderedRefundPage{text(raw["refundPage"]["way"]), textOrNothing(raw["refundPage"]["pageUrl"])};
    if (raw["refundConsent"].isBool()) order.refundConsent = raw["refundConsent"].asBool();
    order.rejectReason = textOrNothing(raw["rejectReason"]);
    return order;
}

std::vector<OrderedOrder> EconomyOrdered::list()
{
    const auto raw = calls_.call(calls_.player(), std::nullopt, base).body();
    std::vector<OrderedOrder> orders;
    if (raw["orders"].isArray())
        for (const auto& o : raw["orders"].items())
            if (o.isObject()) orders.push_back(orderOf(o));
    return orders;
}

OrderedChange EconomyOrdered::choose(const std::string& id, const std::string& choice)
{
    const Json body = Json::object({{"choice", oneOf("choice", choices(), choice)}});
    return changeOf(calls_.call(calls_.player(), std::nullopt, orderedPathOf(id, "choice"), "POST", body).body());
}

OrderedChange EconomyOrdered::setRefundConsent(const std::string& id, bool consent)
{
    return changeOf(calls_.call(calls_.player(), std::nullopt, orderedPathOf(id, "refund-consent"), "POST", Json::object({{"consent", consent}})).body());
}

OrderedOrder EconomyOrdered::reportRefundPage(const std::string& id, const std::string& event)
{
    const Json body = Json::object({{"event", oneOf("event", pageEvents(), event)}});
    return preparationOf(calls_.call(calls_.player(), std::nullopt, orderedPathOf(id, "refund-page"), "POST", body).body());
}
}  // namespace krtu::detail
