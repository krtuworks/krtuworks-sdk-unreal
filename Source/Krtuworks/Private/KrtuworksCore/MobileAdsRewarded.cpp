#include "MobileAdsRewarded.h"

#include "MobileAdsSupport.h"

namespace krtu::detail
{
using adsupport::findPlacement;
using adsupport::resultOf;
using adsupport::rewardOf;
using adsupport::unavailableCode;
using adsupport::yes;

AdsRewarded::AdsRewarded(const AdsPlumbing& plumbing, AdsModel& model, AdsConsent& consent, AdsFullScreen& screen) : AdsPlumbing(plumbing), model_(model), consent_(consent), screen_(screen)
{
}

AdResult AdsRewarded::showRewarded(const std::string& placement)
{
    return rewarded(std::nullopt, placement);
}

AdResult AdsRewarded::showBoost(const std::string& ticketId)
{
    return rewarded(ticketId, std::string());
}

AdResult AdsRewarded::rewarded(const std::optional<std::string>& boostTicketId, const std::string& fixedPlacement)
{
    gate();
    if (!screen_.enterFullScreen()) return resultOf(AdOutcome::Unavailable, "another_ad_showing");
    try
    {
        const auto result = rewardedCore(boostTicketId, fixedPlacement);
        screen_.leaveFullScreen();
        return result;
    }
    catch (...)
    {
        screen_.leaveFullScreen();
        throw;
    }
}

AdResult AdsRewarded::rewardedCore(const std::optional<std::string>& boostTicketId, const std::string& fixedPlacement)
{
    const auto adStatus = model_.status();
    const auto mode = adStatus.mode;
    if (mode == AdMode::Off) return resultOf(AdOutcome::Unavailable, "ads_not_allowed");
    const AdPlacementStatus* named = nullptr;
    if (!boostTicketId) named = findPlacement(adStatus, fixedPlacement);
    else
    {
        for (const auto& offer : adStatus.offers)
        {
            if (offer.ticketId == *boostTicketId) named = findPlacement(adStatus, offer.placement);
        }
    }
    if (!named) return resultOf(AdOutcome::Unavailable, "placement_not_found");
    if (named->unsupported || !supports(named->network, named->type)) return resultOf(AdOutcome::Unavailable, "unsupported_network");
    IAdsBridge& bridge = *bridgeFor(named->network);
    // The network's consent comes before the ticket: a ticket is never spent on an ad that cannot be requested.
    if (!consent_.consented(bridge)) return resultOf(AdOutcome::Unavailable, "consent");
    const auto session = sessionId();
    // One request id for the call: a repeat after a lost answer is the same ticket, not a second one.
    Json body = Json::object({{"sessionId", session}, {"requestId", uuidV7()}});
    try
    {
        if (boostTicketId)
        {
            const auto path = "/v1/me/ads/rewarded/" + urlEncode(*boostTicketId);
            const auto claimed = sendOnceMore(path + "/claim", body);
            if (!claimed) return resultOf(AdOutcome::Unavailable, "no_answer");
            if (!yes(claimed->body()["mayShow"])) return notShowable(*claimed);
            const auto ticket = claimed->body()["ticket"];
            return showTicket(bridge, path, session, ticket, ticket.getString("placement").value_or(""), mode);
        }
        body["placement"] = fixedPlacement;
        const auto issued = sendOnceMore("/v1/me/ads/rewarded", body);
        if (!issued) return resultOf(AdOutcome::Unavailable, "no_answer");
        if (!yes(issued->body()["mayShow"])) return notShowable(*issued);
        const auto ticket = issued->body()["ticket"];
        return showTicket(bridge, "/v1/me/ads/rewarded/" + urlEncode(ticket.getString("ticketId").value_or("")), session, ticket, fixedPlacement, mode);
    }
    catch (const Error& err)
    {
        if (unavailableCode(err.code())) return resultOf(AdOutcome::Unavailable, err.code());
        throw;
    }
}

AdResult AdsRewarded::showTicket(IAdsBridge& bridge, const std::string& ticketPath, const std::string& session, const Json& ticket, const std::string& placement, AdMode mode)
{
    const auto shown = bridge.showRewarded(placement, ticket.getString("adUnit"), ticket.getString("customData").value_or(""), ticket.getString("userId").value_or(""),
        mode == AdMode::NonPersonalized);
    const bool ok = shown.kind == AdShowKind::Shown;
    // The outcome is for the server's records only: it neither pays the reward nor reopens the ticket.
    quietly([this, &ticketPath, &session, ok, &shown] {
        auto body = Json::object({{"sessionId", session}, {"outcome", ok ? "SHOWN" : "FAILED"}});
        if (!ok && !shown.reason.empty()) body["reason"] = shown.reason;
        call(ticketPath + "/outcome", "POST", std::move(body));
    });
    AdResult result = resultOf(ok ? AdOutcome::Shown : AdOutcome::Failed, ok ? "" : shown.reason);
    result.ticketId = ticket.getString("ticketId");
    result.ref = ticket.getString("ref");
    if (ticket["reward"].isObject()) result.reward = rewardOf(ticket["reward"]);
    return result;
}
}  // namespace krtu::detail
