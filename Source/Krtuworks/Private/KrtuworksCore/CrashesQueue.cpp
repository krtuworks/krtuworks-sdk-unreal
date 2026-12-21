#include "CrashesQueue.h"
#include "OwnerData.h"

#include <algorithm>

namespace krtu::detail
{
std::string CrashesQueue::prefix(const std::string& who) const
{
    return "krtu:" + opts_.clientId + ":crashes:" + who + ":";
}

int CrashesQueue::count(const std::string& who)
{
    return static_cast<int>(store_.keys(prefix(who)).size());
}

void CrashesQueue::add(const std::string& who, const std::string& reportId, const Json& record)
{
    putJson(store_, prefix(who) + reportId, record);
}

std::vector<std::pair<std::string, Json>> CrashesQueue::waiting(const std::string& who)
{
    std::vector<std::pair<std::string, Json>> queue;
    for (const auto& key : store_.keys(prefix(who)))
    {
        auto w = getJson(store_, key);
        if (w && w->isObject() && w->getString("reportId")) queue.emplace_back(key, std::move(*w));
        // A report that cannot be read (not JSON, no id) is dropped: it could never be sent.
        else if (store_.get(key)) store_.remove(key);
    }
    std::stable_sort(queue.begin(), queue.end(), [](const auto& a, const auto& b) { return a.second.getInt("madeAt").value_or(0) < b.second.getInt("madeAt").value_or(0); });
    return queue;
}

void CrashesQueue::save(const std::string& key, const Json& record)
{
    putJson(store_, key, record);
}

void CrashesQueue::remove(const std::string& key)
{
    store_.remove(key);
}

void CrashesQueue::move(const std::string& from, const std::string& to)
{
    for (const auto& key : store_.keys(prefix(from)))
    {
        const auto w = getJson(store_, key);
        if (w && w->getString("reportId")) putJson(store_, prefix(to) + *w->getString("reportId"), *w);
        store_.remove(key);
    }
}

void CrashesQueue::drop(const std::string& who)
{
    removeUnder(store_, prefix(who));
}
}  // namespace krtu::detail
