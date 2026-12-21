#include "ErasureNote.h"

#include <algorithm>

#include "Infrastructure.h"
#include "KrtuworksCore/Json.h"

namespace krtu::detail
{
ErasureNote::ErasureNote(KeyValueStore& store, const std::string& clientId, std::shared_ptr<ProcessScope> scope)
    : store_(store), key_("krtu:" + clientId + ":erasing"), scope_(std::move(scope))
{
}

bool ErasureNote::settle(const std::string& subject, bool wanted)
{
    try
    {
        auto lock = NamedLocks::take(key_ + ":lock", scope_);
        auto next = named();
        next.erase(std::remove(next.begin(), next.end(), subject), next.end());
        if (wanted) next.push_back(subject);
        if (next.empty())
        {
            store_.remove(key_);
            return true;
        }
        auto list = Json::array();
        for (const auto& s : next) list.items().push_back(Json(s));
        store_.set(key_, list.dump());
        return true;
    }
    catch (...)
    {
        return false;
    }
}

std::vector<std::string> ErasureNote::named()
{
    std::vector<std::string> out;
    const auto text = store_.get(key_);
    if (!text) return out;
    const auto parsed = Json::parse(*text);
    if (!parsed || !parsed->isArray()) return out;
    for (const auto& item : parsed->items())
        if (item.isString() && !item.asString().empty()) out.push_back(item.asString());
    return out;
}
}  // namespace krtu::detail
