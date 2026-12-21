#include "EconomyRecords.h"

#include <algorithm>

#include "Infrastructure.h"

namespace krtu::detail
{
Json EconomyRecords::all(const std::string& owner)
{
    const auto stored = store_.get(keys_.purchases(owner));
    if (!stored) return Json::object();
    auto parsed = Json::parse(*stored);
    if (parsed && parsed->isObject()) return *parsed;
    // A file that cannot be read is dropped: nothing in it can be found again.
    store_.remove(keys_.purchases(owner));
    return Json::object();
}

void EconomyRecords::put(const std::string& owner, const std::string& requestId, const std::optional<Json>& value)
{
    const auto lock = NamedLocks::take(keys_.purchases(owner) + ":lock", store_);
    auto records = all(owner);
    if (!value) records.erase(requestId);
    else
    {
        records[requestId] = *value;
        while (records.size() > kept)
        {
            const auto& members = records.members();
            // A record without a time counts as the oldest.
            const auto startedAt = [](const auto& member) { return member.second["startedAt"].isInteger() ? member.second["startedAt"].asInt() : std::int64_t(0); };
            auto oldest = std::min_element(members.begin(), members.end(), [&startedAt](const auto& a, const auto& b) { return startedAt(a) < startedAt(b); });
            records.erase(oldest->first);
        }
    }
    if (records.empty()) store_.remove(keys_.purchases(owner));
    else store_.set(keys_.purchases(owner), records.dump());
}

void EconomyRecords::update(const std::string& owner, const std::string& requestId, const std::function<void(Json&)>& change)
{
    const auto lock = NamedLocks::take(keys_.purchases(owner) + ":lock", store_);
    auto records = all(owner);
    auto* found = records.find(requestId);
    if (found == nullptr || !found->isObject()) return;
    change(*found);
    store_.set(keys_.purchases(owner), records.dump());
}
}  // namespace krtu::detail
