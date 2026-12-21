#include "EconomyFillStore.h"

#include <stdexcept>

#include "EconomyParse.h"

namespace krtu::detail
{
using eco::groupOf;
using eco::text;

std::int64_t EconomyFillStore::clockMs() const
{
    return opts_.wallClockMs();
}

bool EconomyFillStore::young(const Json& fill, std::int64_t now) const
{
    if (!fill["createdAt"].isInteger()) return false;
    const auto age = now - fill["createdAt"].asInt();
    return age >= 0 && age < opts_.pendingFillMaxAgeMs;
}

std::vector<Json> EconomyFillStore::stored(const std::string& owner)
{
    const auto raw = store_.get(keys_.of(owner) + ":fills");
    const auto parsed = raw ? Json::parse(*raw) : std::nullopt;
    std::vector<Json> out;
    if (parsed && parsed->isArray())
        for (const auto& f : parsed->items())
            if (f.isObject() && f["index"].isInteger()) out.push_back(f);
    return out;
}

std::vector<Json> EconomyFillStore::pending(const std::string& owner, std::int64_t now)
{
    std::vector<Json> out;
    for (auto& f : stored(owner))
        if (young(f, now)) out.push_back(std::move(f));
    return out;
}

std::set<std::string> EconomyFillStore::pendingSlots(const std::string& owner, std::int64_t now, const std::string& ended)
{
    std::set<std::string> slots;
    for (const auto& p : pending(owner, now))
        if (text(p["requestId"]) != ended) slots.insert(eco::slotKey(groupOf(p), static_cast<int>(p["index"].asInt())));
    return slots;
}

void EconomyFillStore::write(const std::string& key, const Json& fills, std::size_t count)
{
    if (count == 0) store_.remove(key + ":fills");
    else store_.set(key + ":fills", fills.dump());
}

EconomyFillStore::Claim EconomyFillStore::claim(const std::string& owner, const std::string& group, int index, const std::string& itemKey, bool readTried, std::int64_t now)
{
    const auto key = keys_.of(owner);
    const auto lock = keys_.lock(owner);
    const auto all = stored(owner);
    for (const auto& p : all)
        if (groupOf(p) == group && p["index"].asInt() == index && young(p, now)) return Claim{p, std::nullopt, false, true};
    const auto current = copy_.kept(owner);
    if (!current) return Claim{std::nullopt, std::nullopt, true, false};
    if (!readTried && copy_.resyncMarked(owner)) return Claim{std::nullopt, std::nullopt, true, true};
    const Json* slot = nullptr;
    if (const Json* holder = eco::slotsOfGroup(*current, group))
        for (const auto& s : holder->items())
            if (s.isObject() && s["index"].isInteger() && s["index"].asInt() == index) slot = &s;
    if (slot == nullptr) throw std::invalid_argument("fillSlot: the inventory has no slot " + std::to_string(index) + " in the group " + group);
    auto fill = Json::object({{"index", index}, {"itemKey", itemKey}, {"emptyVersion", text((*slot)["emptyVersion"])}, {"requestId", uuidV7()}, {"createdAt", now}});
    if (group != eco::defaultGroup) fill["group"] = group;
    auto rest = Json::array();
    for (const auto& p : all)
        if (groupOf(p) != group || p["index"].asInt() != index) rest.push(p);
    rest.push(fill);
    store_.set(key + ":fills", rest.dump());
    return Claim{std::nullopt, fill, false, true};
}

void EconomyFillStore::remove(const std::string& owner, const std::string& requestId)
{
    const auto lock = keys_.lock(owner);
    auto rest = Json::array();
    std::size_t left = 0;
    for (const auto& p : stored(owner))
        if (text(p["requestId"]) != requestId)
        {
            rest.push(p);
            ++left;
        }
    write(keys_.of(owner), rest, left);
}

bool EconomyFillStore::dropExpired(const std::string& owner, std::int64_t now)
{
    const auto lock = keys_.lock(owner);
    auto live = Json::array();
    std::size_t liveCount = 0;
    const auto all = stored(owner);
    for (const auto& f : all)
        if (young(f, now))
        {
            live.push(f);
            ++liveCount;
        }
    // A record that cannot be read (not JSON, not a list, an entry without an index) is dropped with the expired ones.
    const auto raw = store_.get(keys_.of(owner) + ":fills");
    const auto parsed = raw ? Json::parse(*raw) : std::nullopt;
    const bool damaged = raw && (!parsed || !parsed->isArray() || parsed->size() != all.size());
    if (liveCount == all.size() && !damaged) return false;
    write(keys_.of(owner), live, liveCount);
    copy_.markResyncLocked(owner);
    return true;
}
}  // namespace krtu::detail
