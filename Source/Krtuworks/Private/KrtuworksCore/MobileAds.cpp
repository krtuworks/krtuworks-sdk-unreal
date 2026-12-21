#include "MobileAds.h"

namespace krtu::detail
{
MobileAds::MobileAds(const Resolved& opts, Api& api, KeyValueStore& store, Identity& identity, SessionId sessionId, std::function<bool()> moduleOn, std::vector<std::shared_ptr<IAdsBridge>> bridges)
    : plumbing_(opts, api, store, identity, std::move(sessionId), std::move(moduleOn), std::move(bridges)),
      consent_(plumbing_, [this] { banners_.hideBannersWithoutConsent(); }),
      model_(plumbing_, [this](const AdsStatus& seen) { banners_.hideBannersTheStatusForbids(seen); }),
      ledger_(plumbing_),
      banners_(plumbing_, model_, consent_, ledger_),
      moments_(plumbing_, model_, consent_, screen_),
      rewarded_(plumbing_, model_, consent_, screen_)
{
}

AdsStatus MobileAds::status()
{
    return model_.status();
}

AdTicket MobileAds::ticket(const std::string& ticketId)
{
    return model_.ticket(ticketId);
}

AdResult MobileAds::moment(const std::string& placement, const std::string& momentId)
{
    return moments_.moment(placement, momentId);
}

AdResult MobileAds::showRewarded(const std::string& placement)
{
    return rewarded_.showRewarded(placement);
}

AdResult MobileAds::showBoost(const std::string& ticketId)
{
    return rewarded_.showBoost(ticketId);
}

AdResult MobileAds::appOpen(const std::string& placement, AppOpenTrigger trigger)
{
    return moments_.appOpen(placement, trigger);
}

AdResult MobileAds::showBanner(const std::string& placement, BannerPosition position)
{
    return banners_.showBanner(placement, position);
}

bool MobileAds::hideBanner(const std::string& placement)
{
    return banners_.hideBanner(placement);
}

bool MobileAds::destroyBanner(const std::string& placement)
{
    return banners_.destroyBanner(placement);
}

std::vector<AdCapability> MobileAds::capabilities() const
{
    return plumbing_.capabilities();
}

void MobileAds::screenSizeChanged()
{
    banners_.screenSizeChanged();
}

void MobileAds::refreshBanners()
{
    banners_.refreshBanners();
}

void MobileAds::playerLeaving()
{
    banners_.playerLeaving();
}

void MobileAds::playerChanged()
{
    banners_.playerChanged();
}

void MobileAds::playerSignedIn()
{
    banners_.playerSignedIn();
}

void MobileAds::setAppOpenTimes(std::chrono::milliseconds cooldown, std::chrono::milliseconds quiet)
{
    screen_.setAppOpenTimes(cooldown, quiet);
}

bool MobileAds::privacyOptionsRequired()
{
    return consent_.privacyOptionsRequired();
}

bool MobileAds::showPrivacyOptions()
{
    return consent_.showPrivacyOptions();
}
}  // namespace krtu::detail
