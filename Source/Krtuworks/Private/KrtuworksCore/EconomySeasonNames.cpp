#include "EconomySeasonNames.h"

#include "EconomyParse.h"

namespace krtu::detail::eco
{
namespace
{
/// The seasons of an answer by track: the `seasons` map, and the single `season` as the main track when the map has none.
Json::Members seasonsOf(const Json& raw)
{
    Json::Members found;
    bool main = false;
    for (const auto& member : raw["seasons"].members())
        if (member.second.isObject())
        {
            found.emplace_back(member.first, member.second);
            if (member.first == "main") main = true;
        }
    if (!main && raw["season"].isObject()) found.emplace_back("main", raw["season"]);
    return found;
}
}  // namespace

Json seasonNamesOf(const Json& raw)
{
    auto names = Json::object();
    for (const auto& season : seasonsOf(raw))
        names[season.first] = Json::object({{"key", season.second["key"].isString() ? season.second["key"].asString() : std::string()},
                                            {"name", season.second["name"].isString() ? season.second["name"].asString() : std::string()}});
    return names;
}

Json withSeasonNames(const Json& raw, const Json& names)
{
    const auto rename = [&names](const std::string& track, Json& season)
    {
        const Json& known = names[track];
        season["name"] = known.isObject() && known["key"] == season["key"] ? text(known["name"]) : std::string();
    };
    auto next = raw;
    if (next["season"].isObject()) rename("main", next["season"]);
    if (next["seasons"].isObject())
        for (auto& member : next["seasons"].members())
            if (member.second.isObject()) rename(member.first, member.second);
    return next;
}
}  // namespace krtu::detail::eco
