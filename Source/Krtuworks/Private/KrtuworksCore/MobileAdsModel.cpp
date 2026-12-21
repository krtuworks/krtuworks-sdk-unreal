#include "MobileAdsModel.h"

#include "MobileAdsSupport.h"

namespace krtu::detail
{
using adsupport::modeOf;
using adsupport::rewardOf;
using adsupport::yes;

AdsModel::AdsModel(const AdsPlumbing& plumbing, std::function<void(const AdsStatus&)> statusSeen) : AdsPlumbing(plumbing), statusSeen_(std::move(statusSeen))
{
}

AdsStatus AdsModel::status()
{
    gate();
    const auto body = call("/v1/me/ads", "GET", std::nullopt, {{"sessionId", sessionId()}, {"capabilities", capabilityReport()}}).body();
    AdsStatus status;
    status.enabled = yes(body["enabled"]);
    status.platformEligible = yes(body["platformEligible"]);
    status.mode = modeOf(body.getString("adMode"));
    status.adFree = yes(body["exempt"]["adFree"]);
    status.seasonPass = yes(body["exempt"]["seasonPass"]);
    for (const auto& p : body["placements"].items())
    {
        if (!p.isObject()) continue;
        AdPlacementStatus placement;
        placement.placement = p.getString("placement").value_or("");
        placement.type = p.getString("type").value_or("");
        placement.available = yes(p["available"]);
        placement.rewardKind = p.getString("rewardKind");
        if (p["reward"].isObject()) placement.reward = rewardOf(p["reward"]);
        if (const auto left = p.getInt("remainingToday")) placement.remainingToday = static_cast<int>(*left);
        placement.network = p.getString("network").value_or("");
        placement.unit = p.getString("unit");
        if (const auto hours = p.getInt("intervalHours")) placement.intervalHours = static_cast<int>(*hours);
        placement.unsupported = yes(p["unsupported"]);
        status.placements.push_back(std::move(placement));
    }
    for (const auto& o : body["offers"].items())
    {
        if (!o.isObject()) continue;
        AdOffer offer;
        offer.ticketId = o.getString("ticketId").value_or("");
        offer.ref = o.getString("ref").value_or("");
        offer.placement = o.getString("placement").value_or("");
        offer.kind = o.getString("kind").value_or("");
        offer.reward = rewardOf(o["reward"]);
        offer.startBy = o.getString("startBy").value_or("");
        status.offers.push_back(std::move(offer));
    }
    status.serverTime = body.getString("serverTime").value_or("");
    statusSeen_(status);
    return status;
}

AdTicket AdsModel::ticket(const std::string& ticketId)
{
    gate();
    const auto body = call("/v1/me/ads/rewarded/" + urlEncode(ticketId), "GET", std::nullopt, {{"sessionId", sessionId()}}).body();
    const auto& t = body["ticket"];
    AdTicket result;
    result.ticketId = t.getString("ticketId").value_or("");
    result.placement = t.getString("placement").value_or("");
    result.kind = t.getString("kind").value_or("");
    const auto state = t.getString("state");
    if (state == "CLAIMED") result.state = AdTicketState::Claimed;
    else if (state == "PAID") result.state = AdTicketState::Paid;
    else if (state == "FORFEIT") result.state = AdTicketState::Forfeit;
    else if (state == "ISSUED") result.state = AdTicketState::Issued;
    result.reward = rewardOf(t["reward"]);
    result.ref = t.getString("ref");
    result.startBy = t.getString("startBy").value_or("");
    result.paidAt = t.getString("paidAt");
    return result;
}
}  // namespace krtu::detail
