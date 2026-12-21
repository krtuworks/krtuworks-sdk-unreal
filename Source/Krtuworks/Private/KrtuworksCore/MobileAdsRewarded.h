#pragma once

#include "MobileAdsConsent.h"
#include "MobileAdsFullScreen.h"
#include "MobileAdsModel.h"

namespace krtu::detail
{
/// Rewarded ads: the server issues the ticket, this shows the ad with the ticket's ad unit and verification data and reports the outcome. The reward itself is paid by the server.
class AdsRewarded : public AdsPlumbing
{
public:
    AdsRewarded(const AdsPlumbing& plumbing, AdsModel& model, AdsConsent& consent, AdsFullScreen& screen);

    /// Asks for the fixed reward of a rewarded placement (the ticket counts against the day's limit from here on), shows the ad with the
    /// ticket's ad unit and verification data, and reports the outcome.
    AdResult showRewarded(const std::string& placement);
    /// Claims a boost the app's server announced (it is used up whether or not the ad opens), shows the ad as for showRewarded, reports the outcome.
    AdResult showBoost(const std::string& ticketId);

private:
    /// The one flow of both rewarded calls: a boost names its ticket, a fixed reward its placement.
    AdResult rewarded(const std::optional<std::string>& boostTicketId, const std::string& fixedPlacement);
    AdResult rewardedCore(const std::optional<std::string>& boostTicketId, const std::string& fixedPlacement);
    /// Shows the ad of a claimed ticket with the ticket's own ad unit and verification data, then reports how it went.
    AdResult showTicket(IAdsBridge& bridge, const std::string& ticketPath, const std::string& session, const Json& ticket, const std::string& placement, AdMode mode);

    AdsModel& model_;
    AdsConsent& consent_;
    AdsFullScreen& screen_;
};
}  // namespace krtu::detail
