#include "ToldFixes.h"

#include <algorithm>

namespace krtu::detail
{
SharedLock ToldFixes::hold(const std::string& who)
{
    return NamedLocks::take(keyOf_(who) + ":lock", store_);
}

std::optional<std::vector<std::string>> ToldFixes::readTold(const std::string& who)
{
    const auto kept = getJson(store_, keyOf_(who));
    if (!kept || !kept->isObject()) return std::nullopt;
    std::vector<std::string> ids;
    for (const auto& id : (*kept)["told"].items())
        if (id.isString()) ids.push_back(id.asString());
    return ids;
}

void ToldFixes::writeTold(const std::string& who, const std::vector<std::string>& ids)
{
    auto list = Json::array();
    for (const auto& id : ids) list.push(id);
    putJson(store_, keyOf_(who), Json::object({{"told", list}}));
}

void ToldFixes::keepRecord(const std::string& who)
{
    const auto lock = hold(who);
    if (!store_.get(keyOf_(who))) writeTold(who, {});
}

bool ToldFixes::hasRecord(const std::string& who)
{
    return store_.get(keyOf_(who)).has_value();
}

void ToldFixes::drop(const std::string& who)
{
    store_.remove(keyOf_(who));
}

void ToldFixes::record(const std::string& who, const std::vector<std::string>& accepted)
{
    const auto lock = hold(who);
    const auto current = readTold(who);
    if (!current) return;
    std::vector<std::string> merged;
    std::set<std::string> seen;
    for (const auto* ids : {&accepted, &*current})
        for (const auto& id : *ids)
            if (merged.size() < maxKept && seen.insert(id).second) merged.push_back(id);
    writeTold(who, merged);
}
}  // namespace krtu::detail
