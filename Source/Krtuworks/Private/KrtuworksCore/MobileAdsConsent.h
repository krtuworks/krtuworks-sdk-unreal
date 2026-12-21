#pragma once

#include <functional>
#include <mutex>
#include <set>

#include "MobileAdsPlumbing.h"

namespace krtu::detail
{
/// The ad networks' consent: asking the player once per launch, and the privacy options form.
class AdsConsent : public AdsPlumbing
{
public:
    /// `optionsShown` runs after a privacy options form was shown (the banners of a network whose consent was withdrawn come down).
    AdsConsent(const AdsPlumbing& plumbing, std::function<void()> optionsShown);

    /// Whether the network may show ads now. The consent information is refreshed once per launch whatever the cached state says (the
    /// network's consent rules ask for it, and the player's region or choices may have changed); its form shows only when the refresh
    /// finds the player has to answer. After that, only a state that still needs the player's answer asks again.
    bool consented(IAdsBridge& bridge);
    /// Whether any network's consent rules ask the game to offer the player a way to change the consent answer (a privacy settings entry).
    bool privacyOptionsRequired();
    /// Shows the privacy options form of the first network that needs one, only on the player's action; false when no form was shown.
    bool showPrivacyOptions();

private:
    std::function<void()> optionsShown_;
    std::mutex mutex_;
    /// The bridges whose network's consent refresh has answered this launch: each network keeps its own consent. Guarded by mutex_.
    std::set<const IAdsBridge*> consentRefreshed_;
};
}  // namespace krtu::detail
