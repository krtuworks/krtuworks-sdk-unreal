#include "MobileAdsSupport.h"

#include <chrono>

namespace krtu::detail::adsupport
{
/// The server's refusals of a claim that mean "not for this device or not any more": a result, not a failure.
bool unavailableCode(const std::string& code)
{
    return code == "ads_not_allowed" || code == "ad_already_shown" || code == "ad_taken_elsewhere" || code == "ad_exempt" || code == "ad_not_found" || code == "ticket_not_found" ||
           code == "ticket_already_claimed" || code == "ticket_taken_elsewhere" || code == "ticket_expired" || code == "daily_cap_reached" || code == "ad_overlaps_other";
}

AdMode modeOf(const std::optional<std::string>& wire)
{
    if (wire == "STANDARD") return AdMode::Standard;
    if (wire == "NON_PERSONALIZED") return AdMode::NonPersonalized;
    return AdMode::Off;
}

AdReward rewardOf(const Json& raw)
{
    AdReward reward;
    reward.currency = raw.getString("currency");
    reward.amount = raw.getInt("amount").value_or(0);
    reward.item = raw.getString("item");
    reward.qty = static_cast<int>(raw.getInt("qty").value_or(0));
    return reward;
}

AdResult resultOf(AdOutcome outcome, std::string reason)
{
    AdResult result;
    result.outcome = outcome;
    result.reason = std::move(reason);
    return result;
}

bool yes(const Json& value)
{
    return value.isBool() && value.asBool();
}

std::int64_t steadyMs()
{
    return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count() + 1;
}

const AdPlacementStatus* findPlacement(const AdsStatus& status, const std::string& placement)
{
    for (const auto& p : status.placements)
    {
        if (p.placement == placement) return &p;
    }
    return nullptr;
}

std::vector<std::string> formatsOf(IAdsBridge& bridge)
{
    if (auto* formats = bridge.asFormats()) return formats->formats();
    return {"FULLSCREEN", "REWARDED"};
}
}  // namespace krtu::detail::adsupport
