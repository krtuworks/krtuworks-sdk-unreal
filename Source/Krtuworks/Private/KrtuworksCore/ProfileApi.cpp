#include "ProfileApi.h"

#include <algorithm>
#include <stdexcept>

namespace krtu::detail
{
ProfileApi::ProfileApi(const Resolved& opts, Api& api) : opts_(opts), api_(api)
{
}

Json ProfileApi::status()
{
    PlayerCall call;
    call.query = {{"platform", opts_.platform}};
    return api_.player("/v1/me/status", call).body();
}

PlayerProfile ProfileApi::profile()
{
    return PlayerProfile::fromJson(api_.player("/v1/me/profile", PlayerCall()).body());
}

PlayerProfile ProfileApi::update(const Json& fields)
{
    if (!fields.isObject()) throw std::invalid_argument("the profile's fields are an object");
    PlayerCall call;
    call.method = "PUT";
    call.json = Json::object({{"fields", fields}, {"platform", opts_.platform}, {"build", opts_.build}});
    return PlayerProfile::fromJson(api_.player("/v1/me/profile", call).body());
}

const std::vector<std::string>& ProfileApi::avatarReportReasons()
{
    static const std::vector<std::string> reasons = {"SEXUAL", "HATE", "VIOLENCE", "IMPERSONATION", "SPAM", "OTHER"};
    return reasons;
}

bool ProfileApi::reportAvatar(const std::string& subject, const std::string& reason, const std::string& note)
{
    if (!isPairwiseSubject(subject)) throw std::invalid_argument("name the player by the subject the app knows them by (pw_...)");
    const auto& reasons = avatarReportReasons();
    if (std::find(reasons.begin(), reasons.end(), reason) == reasons.end()) throw std::invalid_argument("reason is one of SEXUAL, HATE, VIOLENCE, IMPERSONATION, SPAM, OTHER");
    const auto trimmed = trimSpace(note);
    if (utf16Length(trimmed) > 300) throw std::invalid_argument("a note is at most 300 characters");
    PlayerCall call;
    call.method = "POST";
    call.json = Json::object({{"reason", reason}});
    if (!trimmed.empty()) (*call.json)["note"] = trimmed;
    const auto answer = api_.player("/v1/players/" + urlEncode(subject) + "/avatar-report", call);
    const auto& already = answer.body()["already"];
    return already.isBool() && already.asBool();
}
}  // namespace krtu::detail
