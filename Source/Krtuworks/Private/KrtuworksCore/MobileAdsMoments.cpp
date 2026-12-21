#include "MobileAdsMoments.h"

#include "MobileAdsSupport.h"

namespace krtu::detail
{
using adsupport::findPlacement;
using adsupport::resultOf;
using adsupport::steadyMs;
using adsupport::unavailableCode;
using adsupport::yes;

AdsMoments::AdsMoments(const AdsPlumbing& plumbing, AdsModel& model, AdsConsent& consent, AdsFullScreen& screen) : AdsPlumbing(plumbing), model_(model), consent_(consent), screen_(screen)
{
}

AdResult AdsMoments::moment(const std::string& placement, const std::string& momentId)
{
    gate();
    if (!screen_.enterFullScreen()) return resultOf(AdOutcome::Unavailable, "another_ad_showing");
    try
    {
        const auto result = momentCore(placement, momentId);
        screen_.leaveFullScreen();
        return result;
    }
    catch (...)
    {
        screen_.leaveFullScreen();
        throw;
    }
}

AdResult AdsMoments::momentCore(const std::string& placement, const std::string& momentId)
{
    // The age rule comes first: for a player who may see no ad nothing is reported, asked or claimed.
    const auto adStatus = model_.status();
    const auto mode = adStatus.mode;
    if (mode == AdMode::Off) return resultOf(AdOutcome::Unavailable, "ads_not_allowed");
    // A placement this build cannot show is no fill before anything is reported: the moment is not counted for an ad that cannot open.
    const auto* known = findPlacement(adStatus, placement);
    if (!known) return resultOf(AdOutcome::Unavailable, "placement_not_found");
    if (known->type == "APP_OPEN") return resultOf(AdOutcome::Unavailable, "use_app_open");
    if (known->type == "BANNER") return resultOf(AdOutcome::Unavailable, "use_banner");
    if (known->unsupported || !supports(known->network, known->type)) return resultOf(AdOutcome::Unavailable, "unsupported_network");
    IAdsBridge& bridge = *bridgeFor(known->network);
    const auto session = sessionId();
    const auto moment = sendOnceMore("/v1/me/ads/moments", Json::object({{"placement", placement}, {"sessionId", session}, {"momentId", momentId}}));
    if (!moment) return resultOf(AdOutcome::Unavailable, "no_answer");
    const auto showId = moment->body().getString("showId");
    if (!yes(moment->body()["show"]) || !showId) return resultOf(AdOutcome::Unavailable, "no_show");
    // The network's consent comes before the claim: a right is never spent on an ad that cannot be requested.
    if (!consent_.consented(bridge)) return resultOf(AdOutcome::Unavailable, "consent");
    try
    {
        const auto claimed = sendOnceMore("/v1/me/ads/fullscreen/" + urlEncode(*showId) + "/claim", Json::object({{"sessionId", session}, {"requestId", uuidV7()}}));
        if (!claimed) return resultOf(AdOutcome::Unavailable, "no_answer");
        if (!yes(claimed->body()["mayShow"])) return notShowable(*claimed);
    }
    catch (const Error& err)
    {
        if (unavailableCode(err.code())) return resultOf(AdOutcome::Unavailable, err.code());
        throw;
    }
    const auto shown = bridge.showInterstitial(placement, moment->body().getString("unit"), mode == AdMode::NonPersonalized);
    return shown.kind == AdShowKind::Shown ? resultOf(AdOutcome::Shown, "") : resultOf(AdOutcome::Failed, shown.reason);
}

AdResult AdsMoments::appOpen(const std::string& placement, AppOpenTrigger trigger)
{
    gate();
    const auto now = steadyMs();
    if (screen_.appOpenCoolingDown(now)) return resultOf(AdOutcome::Unavailable, "cooldown");
    if (!screen_.enterFullScreen()) return resultOf(AdOutcome::Unavailable, "another_ad_showing");
    try
    {
        screen_.markAppOpenAsked(now);
        const auto adStatus = model_.status();
        AdResult result = [&]() -> AdResult {
            if (adStatus.mode == AdMode::Off) return resultOf(AdOutcome::Unavailable, "ads_not_allowed");
            if (const auto why = notShowableReason(adStatus, placement, "APP_OPEN")) return resultOf(AdOutcome::Unavailable, *why);
            IAdsFormatsBridge* const formats = bridgeFor(findPlacement(adStatus, placement)->network)->asFormats();
            const auto session = sessionId();
            const auto momentId = std::string(trigger == AppOpenTrigger::ColdStart ? "cold-" : "fg-") + uuidV7();
            const auto moment = sendOnceMore("/v1/me/ads/moments", Json::object({{"placement", placement}, {"sessionId", session}, {"momentId", momentId}}));
            if (!moment) return resultOf(AdOutcome::Unavailable, "no_answer");
            const auto showId = moment->body().getString("showId");
            if (!yes(moment->body()["show"]) || !showId) return resultOf(AdOutcome::Unavailable, "no_show");
            if (!consent_.consented(*formats)) return resultOf(AdOutcome::Unavailable, "consent");
            try
            {
                const auto claimed = sendOnceMore("/v1/me/ads/fullscreen/" + urlEncode(*showId) + "/claim", Json::object({{"sessionId", session}, {"requestId", uuidV7()}}));
                if (!claimed) return resultOf(AdOutcome::Unavailable, "no_answer");
                if (!yes(claimed->body()["mayShow"])) return notShowable(*claimed);
            }
            catch (const Error& err)
            {
                if (unavailableCode(err.code())) return resultOf(AdOutcome::Unavailable, err.code());
                throw;
            }
            const auto shown = formats->showAppOpen(placement, moment->body().getString("unit"), adStatus.mode == AdMode::NonPersonalized);
            return shown.kind == AdShowKind::Shown ? resultOf(AdOutcome::Shown, "") : resultOf(AdOutcome::Failed, shown.reason);
        }();
        screen_.leaveFullScreen();
        return result;
    }
    catch (...)
    {
        screen_.leaveFullScreen();
        throw;
    }
}
}  // namespace krtu::detail
