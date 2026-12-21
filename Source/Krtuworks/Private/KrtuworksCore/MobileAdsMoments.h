#pragma once

#include "MobileAdsConsent.h"
#include "MobileAdsFullScreen.h"
#include "MobileAdsModel.h"

namespace krtu::detail
{
/// The full-screen ads the server decides on: a moment the game reports, and the app-open ad. The right to show is claimed before the network is asked.
class AdsMoments : public AdsPlumbing
{
public:
    AdsMoments(const AdsPlumbing& plumbing, AdsModel& model, AdsConsent& consent, AdsFullScreen& screen);

    /// Reports a moment to a full-screen placement; when the server says an ad is due, claims the right and shows the ad once.
    AdResult moment(const std::string& placement, const std::string& momentId);
    AdResult appOpen(const std::string& placement, AppOpenTrigger trigger);

private:
    AdResult momentCore(const std::string& placement, const std::string& momentId);

    AdsModel& model_;
    AdsConsent& consent_;
    AdsFullScreen& screen_;
};
}  // namespace krtu::detail
