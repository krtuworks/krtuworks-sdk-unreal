#pragma once

#include <chrono>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "Api.h"
#include "OwnerData.h"
#include "MobileAdsBanners.h"
#include "MobileAdsConsent.h"
#include "MobileAdsFullScreen.h"
#include "MobileAdsLedger.h"
#include "MobileAdsModel.h"
#include "MobileAdsMoments.h"
#include "MobileAdsPlumbing.h"
#include "MobileAdsRewarded.h"

namespace krtu::detail
{
/// Ads on a phone by placement, the C++ twin of the Unity package's mobile ads: the server decides when a full-screen ad is due (a moment the
/// game reports) and issues the ticket of a rewarded ad; the parts of this class ask, claim, and only then have the ad network show the ad. Showing is
/// the bridge's job; the reward itself is paid by the server when the ad network confirms the ad to it. An ad that cannot be shown is a
/// result, never an exception, and a claimed right is never given back.
class MobileAds
{
public:
    using SessionId = AdsPlumbing::SessionId;

    MobileAds(const Resolved& opts, Api& api, KeyValueStore& store, Identity& identity, SessionId sessionId, std::function<bool()> moduleOn, std::vector<std::shared_ptr<IAdsBridge>> bridges);

    AdsStatus status();
    AdTicket ticket(const std::string& ticketId);
    AdResult moment(const std::string& placement, const std::string& momentId);
    AdResult showRewarded(const std::string& placement);
    AdResult showBoost(const std::string& ticketId);

    std::vector<AdCapability> capabilities() const;
    AdResult appOpen(const std::string& placement, AppOpenTrigger trigger);
    AdResult showBanner(const std::string& placement, BannerPosition position);
    bool hideBanner(const std::string& placement);
    bool destroyBanner(const std::string& placement);
    void screenSizeChanged();
    void refreshBanners();
    void playerLeaving();
    void playerChanged();
    void playerSignedIn();
    void setAppOpenTimes(std::chrono::milliseconds cooldown, std::chrono::milliseconds quiet);

    bool privacyOptionsRequired();
    bool showPrivacyOptions();

private:
    AdsPlumbing plumbing_;
    AdsFullScreen screen_;
    AdsConsent consent_;
    AdsModel model_;
    AdsLedger ledger_;
    AdsBanners banners_;
    AdsMoments moments_;
    AdsRewarded rewarded_;
};
}  // namespace krtu::detail
