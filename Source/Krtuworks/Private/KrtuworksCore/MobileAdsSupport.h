#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "Api.h"

namespace krtu::detail::adsupport
{
/// The server's refusals of a claim that mean "not for this device or not any more": a result, not a failure.
bool unavailableCode(const std::string& code);
AdMode modeOf(const std::optional<std::string>& wire);
AdReward rewardOf(const Json& raw);
AdResult resultOf(AdOutcome outcome, std::string reason);
bool yes(const Json& value);
std::int64_t steadyMs();
const AdPlacementStatus* findPlacement(const AdsStatus& status, const std::string& placement);
/// The formats a bridge serves: a bridge that is only an IAdsBridge serves full-screen and rewarded ads.
std::vector<std::string> formatsOf(IAdsBridge& bridge);
}  // namespace krtu::detail::adsupport
