#include "MobileAdsConsent.h"

namespace krtu::detail
{
AdsConsent::AdsConsent(const AdsPlumbing& plumbing, std::function<void()> optionsShown) : AdsPlumbing(plumbing), optionsShown_(std::move(optionsShown))
{
}

bool AdsConsent::consented(IAdsBridge& bridge)
{
    AdConsent state;
    bool refreshed;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        refreshed = consentRefreshed_.count(&bridge) > 0;
    }
    if (!refreshed)
    {
        state = bridge.requestConsent();
        // An unknown answer is a refresh that did not happen: the next ad asks again.
        if (state != AdConsent::Unknown)
        {
            std::lock_guard<std::mutex> lock(mutex_);
            consentRefreshed_.insert(&bridge);
        }
    }
    else
    {
        state = bridge.consent();
        if (state == AdConsent::Unknown || state == AdConsent::Required) state = bridge.requestConsent();
    }
    return state == AdConsent::Obtained || state == AdConsent::NotRequired;
}

bool AdsConsent::privacyOptionsRequired()
{
    gate();
    for (const auto& bridge : bridges_)
    {
        consented(*bridge);
        if (bridge->privacyOptionsRequired()) return true;
    }
    return false;
}

bool AdsConsent::showPrivacyOptions()
{
    gate();
    for (const auto& bridge : bridges_)
    {
        if (!bridge->privacyOptionsRequired()) continue;
        const bool shown = bridge->showPrivacyOptions();
        if (shown) optionsShown_();
        return shown;
    }
    return false;
}
}  // namespace krtu::detail
