#include "MobileAdsBanners.h"

#include "MobileAdsSupport.h"

namespace krtu::detail
{
using adsupport::findPlacement;
using adsupport::resultOf;

AdsBanners::AdsBanners(const AdsPlumbing& plumbing, AdsModel& model, AdsConsent& consent, AdsLedger& ledger) : AdsPlumbing(plumbing), model_(model), consent_(consent), ledger_(ledger)
{
}

AdResult AdsBanners::showBanner(const std::string& placement, BannerPosition position)
{
    gate();
    const auto adStatus = model_.status();
    if (adStatus.mode == AdMode::Off) return resultOf(AdOutcome::Unavailable, "ads_not_allowed");
    if (const auto why = notShowableReason(adStatus, placement, "BANNER")) return resultOf(AdOutcome::Unavailable, *why);
    IAdsFormatsBridge* const formats = bridgeFor(findPlacement(adStatus, placement)->network)->asFormats();
    if (!consent_.consented(*formats)) return resultOf(AdOutcome::Unavailable, "consent");
    const auto current = identity_.player();
    if (!current) throw Error("signed_out", "No player is signed in.");
    const std::string owner = current->subject;
    const std::string session = sessionId();
    const auto shown = formats->showBanner(placement, findPlacement(adStatus, placement)->unit, position, adStatus.mode == AdMode::NonPersonalized);
    if (shown.kind != AdShowKind::Shown) return resultOf(AdOutcome::Failed, shown.reason);
    {
        std::lock_guard<std::mutex> lock(mutex_);
        banners_[placement] = AdsBannerScope{owner, session, formats};
    }
    // The player changed while the network was loading the banner: it is not theirs to see.
    const auto now = identity_.player();
    if (!now || now->subject != owner)
    {
        hideAllBanners();
        return resultOf(AdOutcome::Unavailable, "context_changed");
    }
    return resultOf(AdOutcome::Shown, "");
}

void AdsBanners::countBannerImpressions(IAdsFormatsBridge& formats, const std::string& placement)
{
    AdsBannerScope scope;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        const auto found = banners_.find(placement);
        if (found == banners_.end()) return;
        scope = found->second;
    }
    const int count = formats.takeBannerImpressions(placement);
    if (count < 1) return;
    ledger_.add(scope, placement, count);
}

void AdsBanners::takeBannerDown(const std::string& placement)
{
    IAdsFormatsBridge* formats = nullptr;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        const auto found = banners_.find(placement);
        if (found == banners_.end()) return;
        formats = found->second.formats;
    }
    quietly([formats, &placement] { formats->destroyBanner(placement); });
    countBannerImpressions(*formats, placement);
    std::lock_guard<std::mutex> lock(mutex_);
    banners_.erase(placement);
}

void AdsBanners::hideAllBanners()
{
    std::vector<std::string> all;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        for (const auto& entry : banners_) all.push_back(entry.first);
    }
    for (const auto& placement : all) takeBannerDown(placement);
}

void AdsBanners::hideBannersTheStatusForbids(const AdsStatus& status)
{
    std::vector<std::string> forbidden;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        for (const auto& entry : banners_)
        {
            const auto* found = findPlacement(status, entry.first);
            if (status.mode == AdMode::Off || !found || !found->available || found->unsupported) forbidden.push_back(entry.first);
        }
    }
    if (forbidden.empty()) return;
    for (const auto& placement : forbidden) takeBannerDown(placement);
    // A report for the studio's eyes only.
    quietly([this] { ledger_.report(); });
}

void AdsBanners::hideBannersWithoutConsent()
{
    std::set<IAdsFormatsBridge*> shown;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        for (const auto& entry : banners_) shown.insert(entry.second.formats);
    }
    bool withdrawn = false;
    for (auto* formats : shown)
    {
        const auto state = formats->consent();
        if (state == AdConsent::Obtained || state == AdConsent::NotRequired) continue;
        std::vector<std::string> theirs;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            for (const auto& entry : banners_)
            {
                if (entry.second.formats == formats) theirs.push_back(entry.first);
            }
        }
        for (const auto& placement : theirs) takeBannerDown(placement);
        withdrawn = true;
    }
    if (!withdrawn) return;
    quietly([this] { ledger_.report(); });
}

void AdsBanners::refreshBanners()
{
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (banners_.empty() || bridges_.empty()) return;
    }
    gate();
    model_.status();
    hideBannersWithoutConsent();
}

void AdsBanners::playerLeaving()
{
    hideAllBanners();
    ledger_.report();
}

void AdsBanners::playerChanged()
{
    hideAllBanners();
}

void AdsBanners::playerSignedIn()
{
    ledger_.report();
}

bool AdsBanners::hideBanner(const std::string& placement)
{
    IAdsFormatsBridge* formats = nullptr;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        const auto found = banners_.find(placement);
        if (found != banners_.end()) formats = found->second.formats;
    }
    if (!formats) return false;
    const bool hidden = formats->hideBanner(placement);
    countBannerImpressions(*formats, placement);
    quietly([this] { ledger_.report(); });
    return hidden;
}

bool AdsBanners::destroyBanner(const std::string& placement)
{
    IAdsFormatsBridge* formats = nullptr;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        const auto found = banners_.find(placement);
        if (found != banners_.end()) formats = found->second.formats;
    }
    if (!formats) return false;
    const bool destroyed = formats->destroyBanner(placement);
    countBannerImpressions(*formats, placement);
    {
        std::lock_guard<std::mutex> lock(mutex_);
        banners_.erase(placement);
    }
    quietly([this] { ledger_.report(); });
    return destroyed;
}

void AdsBanners::screenSizeChanged()
{
    std::set<IAdsFormatsBridge*> shown;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        for (const auto& entry : banners_) shown.insert(entry.second.formats);
    }
    for (auto* formats : shown) formats->relayoutBanners();
}
}  // namespace krtu::detail
