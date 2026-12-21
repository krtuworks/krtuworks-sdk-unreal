#include "CrashesModel.h"

namespace krtu::detail
{
Json CrashLaunch::toJson() const
{
    auto json = Json::object({{"id", id}, {"owner", owner}, {"build", build}, {"startedAt", startedAt}, {"beatAt", beatAt}, {"foreground", foreground}});
    if (sessionId) json["sessionId"] = *sessionId;
    if (lowMemoryAt) json["lowMemoryAt"] = *lowMemoryAt;
    if (usedMb) json["usedMb"] = *usedMb;
    if (availableMb) json["availableMb"] = *availableMb;
    return json;
}

std::optional<CrashLaunch> CrashLaunch::fromJson(const Json& json)
{
    if (!json.isObject() || !json.getString("id") || !json.getInt("beatAt")) return std::nullopt;
    CrashLaunch l;
    l.id = *json.getString("id");
    l.owner = json.getString("owner").value_or(anonOwner);
    l.build = json.getString("build").value_or("");
    l.sessionId = json.getString("sessionId");
    l.startedAt = json.getInt("startedAt").value_or(0);
    l.beatAt = *json.getInt("beatAt");
    l.foreground = json.getBool("foreground").value_or(false);
    l.lowMemoryAt = json.getInt("lowMemoryAt");
    if (const auto v = json.getInt("usedMb")) l.usedMb = static_cast<int>(*v);
    if (const auto v = json.getInt("availableMb")) l.availableMb = static_cast<int>(*v);
    return l;
}
}  // namespace krtu::detail
