#include "MobileStoreRecords.h"

namespace krtu::detail
{
MobileStoreRecords::MobileStoreRecords(const MobileStorePlumbing& plumbing) : MobileStorePlumbing(plumbing)
{
}

std::string MobileStoreRecords::recordsKey(const std::string& owner) const
{
    return "krtu:" + opts_.clientId + ":store:pending:" + owner;
}

SharedLock MobileStoreRecords::hold(const std::string& owner)
{
    return NamedLocks::take(recordsKey(owner) + ":lock", store_);
}

Json MobileStoreRecords::records(const std::string& owner)
{
    const auto stored = store_.get(recordsKey(owner));
    if (!stored) return Json::object();
    auto parsed = Json::parse(*stored);
    return parsed && parsed->isObject() ? *parsed : Json::object();
}

void MobileStoreRecords::record(const std::string& owner, const std::string& requestId, const std::optional<Json>& value)
{
    const auto lock = hold(owner);
    auto all = records(owner);
    if (!value) all.erase(requestId);
    else
    {
        all[requestId] = *value;
        while (all.size() > recordsKept)
        {
            const auto& members = all.members();
            auto oldest = std::min_element(members.begin(), members.end(), [](const auto& a, const auto& b) {
                return a.second["startedAt"].isInteger() && (!b.second["startedAt"].isInteger() || a.second["startedAt"].asInt() < b.second["startedAt"].asInt());
            });
            all.erase(oldest->first);
        }
    }
    if (all.empty()) store_.remove(recordsKey(owner));
    else store_.set(recordsKey(owner), all.dump());
}

void MobileStoreRecords::updateRecord(const std::string& owner, const std::string& requestId, const std::function<void(Json&)>& change)
{
    const auto lock = hold(owner);
    auto all = records(owner);
    auto* found = all.find(requestId);
    if (found == nullptr || !found->isObject()) return;
    change(*found);
    store_.set(recordsKey(owner), all.dump());
}

void MobileStoreRecords::dropOwner(const std::string& owner)
{
    const auto lock = hold(owner);
    store_.remove(recordsKey(owner));
}

void MobileStoreRecords::forget(const std::string& owner, const std::string& purchaseId)
{
    std::vector<std::string> requestIds;
    {
        const auto lock = hold(owner);
        const auto all = records(owner);
        for (const auto& entry : all.members())
            if (entry.second.getString("purchaseId") == std::optional<std::string>(purchaseId)) requestIds.push_back(entry.first);
    }
    for (const auto& requestId : requestIds) record(owner, requestId, std::nullopt);
}
}  // namespace krtu::detail
