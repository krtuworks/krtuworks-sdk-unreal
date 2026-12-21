#include "MobileAdsFullScreen.h"

#include "MobileAdsSupport.h"

namespace krtu::detail
{
using adsupport::steadyMs;

bool AdsFullScreen::enterFullScreen()
{
    bool expected = false;
    return fullScreenBusy_.compare_exchange_strong(expected, true);
}

void AdsFullScreen::leaveFullScreen()
{
    lastFullScreenEndMs_.store(steadyMs());
    fullScreenBusy_.store(false);
}

void AdsFullScreen::setAppOpenTimes(std::chrono::milliseconds cooldown, std::chrono::milliseconds quiet)
{
    appOpenCooldownMs_.store(cooldown.count());
    appOpenQuietMs_.store(quiet.count());
}

bool AdsFullScreen::appOpenCoolingDown(std::int64_t now) const
{
    return now - lastFullScreenEndMs_.load() < appOpenQuietMs_.load() || now - lastAppOpenAskMs_.load() < appOpenCooldownMs_.load();
}

void AdsFullScreen::markAppOpenAsked(std::int64_t now)
{
    lastAppOpenAskMs_.store(now);
}
}  // namespace krtu::detail
