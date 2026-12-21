#include "PlatformAccount.h"

namespace krtu::detail
{
PlatformAccount::PlatformAccount(const Resolved& opts, KeyValueStore& store, SessionKeeper& sessions) : opts_(opts), store_(store), sessions_(sessions)
{
}

std::string PlatformAccount::achievementsKey() const
{
    return "krtu:" + opts_.clientId + ":platformIds:" + opts_.platform;
}

std::string PlatformAccount::statsKey() const
{
    return "krtu:" + opts_.clientId + ":statIds:" + opts_.platform;
}

bool PlatformAccount::mirroring() const
{
    const auto session = sessions_.session();
    return session && session->platformLink && session->platformLink->state == "ACTIVE";
}

void PlatformAccount::learn(const ProgressView& view)
{
    auto ids = Json::object();
    for (const auto& achievement : view.achievements)
    {
        const auto found = achievement.platformIds.find(opts_.platform);
        if (found != achievement.platformIds.end()) ids[achievement.key] = found->second;
    }
    putJson(store_, achievementsKey(), ids);
    auto statIds = Json::object();
    for (const auto& stat : view.stats)
    {
        const auto found = stat.platformIds.find(opts_.platform);
        if (found != stat.platformIds.end()) statIds[stat.key] = Json::object({{"id", found->second}, {"type", stat.valueType == "integer" ? "INT" : "FLOAT"}});
    }
    putJson(store_, statsKey(), statIds);
}

std::optional<std::string> PlatformAccount::achievementId(const std::string& key)
{
    const auto ids = getJson(store_, achievementsKey());
    return ids ? ids->getString(key) : std::nullopt;
}

std::optional<std::map<std::string, StatPlatformId>> PlatformAccount::statIds()
{
    const auto kept = getJson(store_, statsKey());
    if (!kept) return std::nullopt;
    std::map<std::string, StatPlatformId> ids;
    for (const auto& member : kept->members())
    {
        ids[member.first] = StatPlatformId{member.second.getString("id").value_or(""), member.second.getString("type").value_or("")};
    }
    return ids;
}
}  // namespace krtu::detail
