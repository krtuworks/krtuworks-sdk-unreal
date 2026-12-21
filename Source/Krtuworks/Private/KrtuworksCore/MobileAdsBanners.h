#pragma once

#include <map>
#include <mutex>

#include "MobileAdsConsent.h"
#include "MobileAdsLedger.h"
#include "MobileAdsModel.h"

namespace krtu::detail
{
/// The banners on screen: shown for one account and session, taken down when the server's state, the network's consent or the player no longer allows them.
class AdsBanners : public AdsPlumbing
{
public:
    AdsBanners(const AdsPlumbing& plumbing, AdsModel& model, AdsConsent& consent, AdsLedger& ledger);

    AdResult showBanner(const std::string& placement, BannerPosition position);
    bool hideBanner(const std::string& placement);
    bool destroyBanner(const std::string& placement);
    void screenSizeChanged();
    /// Checks the banners on screen against the server's ad state and the network's consent and takes down the ones that may no longer show (the
    /// age rule or the app's switch turned ads off, an ad-free right began, the player withdrew consent). Does nothing while no banner is up.
    void refreshBanners();
    /// The player is about to leave (a sign-out, a merge): the banners come down and their impressions go to the server under this player's own session.
    void playerLeaving();
    /// The player already changed: the banners come down, and what they counted stays under the player and session that counted it until that player can send it.
    void playerChanged();
    /// A player is signed in: what an earlier visit of this player left unsent goes to the server.
    void playerSignedIn();
    void hideBannersTheStatusForbids(const AdsStatus& status);
    void hideBannersWithoutConsent();

private:
    /// Removes a banner and puts what it counted on the ledger under the account and session it was shown to.
    void takeBannerDown(const std::string& placement);
    void hideAllBanners();
    /// The impressions the network counted since the last take go on the ledger under the account and session the banner was shown to.
    void countBannerImpressions(IAdsFormatsBridge& formats, const std::string& placement);

    AdsModel& model_;
    AdsConsent& consent_;
    AdsLedger& ledger_;
    std::mutex mutex_;
    std::map<std::string, AdsBannerScope> banners_;
};
}  // namespace krtu::detail
