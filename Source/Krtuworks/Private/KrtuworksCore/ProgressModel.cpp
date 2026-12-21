#include "ProgressModel.h"

namespace krtu::detail
{
namespace
{
std::vector<FrozenOp> opsFrom(const Json& json)
{
    std::vector<FrozenOp> ops;
    for (const auto& item : json.items())
    {
        FrozenOp op;
        op.opId = item.getString("opId").value_or("");
        op.type = item.getString("type").value_or("");
        op.key = item.getString("key").value_or("");
        op.value = item.getNumber("value");
        op.details = item.getString("details");
        op.fromPlatform = item.getBool("fromPlatform").value_or(false);
        if (!op.opId.empty()) ops.push_back(std::move(op));
    }
    return ops;
}
}  // namespace

Json opsJson(const std::vector<FrozenOp>& ops)
{
    auto list = Json::array();
    for (const auto& op : ops) list.push(op.toJson());
    return list;
}

Json FrozenOp::toJson() const
{
    auto json = Json::object({{"opId", opId}, {"type", type}, {"key", key}});
    if (value) json["value"] = *value;
    if (details) json["details"] = *details;
    if (fromPlatform) json["fromPlatform"] = true;
    return json;
}

Json ProgressState::toJson() const
{
    auto statsJson = Json::object();
    for (const auto& s : stats)
    {
        auto pendingJson = Json::array();
        for (const auto& c : s.second.pending) pendingJson.push(Json::object({{"op", c.op}, {"value", c.value}}));
        statsJson[s.first] = Json::object({{"inFlight", opsJson(s.second.inFlight)}, {"pending", pendingJson}});
    }
    auto unlocksJson = Json::object();
    for (const auto& u : unlocks) unlocksJson[u.first] = Json::object({{"inFlight", opsJson(u.second.inFlight)}, {"pending", u.second.pending}});
    auto scoresJson = Json::object();
    for (const auto& b : scores)
    {
        auto pendingJson = Json::array();
        for (const auto& c : b.second.pending)
        {
            auto item = Json::object({{"value", c.value}});
            if (c.details) item["details"] = *c.details;
            if (c.fromPlatform) item["fromPlatform"] = true;
            pendingJson.push(item);
        }
        scoresJson[b.first] = Json::object({{"inFlight", opsJson(b.second.inFlight)}, {"pending", pendingJson}});
    }
    return Json::object({{"stats", statsJson}, {"unlocks", unlocksJson}, {"scores", scoresJson}});
}

ProgressState ProgressState::fromJson(const Json& json)
{
    ProgressState state;
    for (const auto& s : json["stats"].members())
    {
        StatEntry entry;
        entry.inFlight = opsFrom(s.second["inFlight"]);
        for (const auto& c : s.second["pending"].items()) entry.pending.push_back(Contribution{c.getString("op").value_or("add"), c.getNumber("value").value_or(0)});
        state.stats[s.first] = std::move(entry);
    }
    for (const auto& u : json["unlocks"].members())
    {
        UnlockEntry entry;
        entry.inFlight = opsFrom(u.second["inFlight"]);
        entry.pending = u.second.getBool("pending").value_or(false);
        state.unlocks[u.first] = std::move(entry);
    }
    for (const auto& b : json["scores"].members())
    {
        ScoreEntry entry;
        entry.inFlight = opsFrom(b.second["inFlight"]);
        for (const auto& c : b.second["pending"].items())
            entry.pending.push_back(ScoreContribution{c.getNumber("value").value_or(0), c.getString("details"), c.getBool("fromPlatform").value_or(false)});
        state.scores[b.first] = std::move(entry);
    }
    return state;
}
}  // namespace krtu::detail
