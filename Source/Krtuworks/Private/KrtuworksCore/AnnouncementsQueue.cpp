#include "AnnouncementsQueue.h"
#include "OwnerData.h"

#include <algorithm>

#include "AnnouncementsParse.h"

namespace krtu::detail
{
AnnouncementsQueue::AnnouncementsQueue(KeyValueStore& store, AnnouncementsCopies& copies, AnnouncementsTickets& tickets, AnnouncementsTiming& timing,
    const AnnouncementsWire& wire, Deps deps)
    : store_(store), copies_(copies), tickets_(tickets), timing_(timing), wire_(wire), deps_(std::move(deps))
{
}

std::string AnnouncementsQueue::prefix(const std::string& owner) const
{
    return copies_.key(owner) + ":q:";
}

std::optional<std::size_t> AnnouncementsQueue::droppable(const std::vector<Json>& entries)
{
    for (std::size_t i = 0; i < entries.size(); ++i)
    {
        if (ann::text(entries[i], "type") == "offered") return i;
    }
    std::set<std::string> closing;
    for (const auto& e : entries)
    {
        const auto type = ann::text(e, "type");
        if (type == "close" || type == "click") closing.insert(ann::text(e, "id"));
    }
    for (std::size_t i = 0; i < entries.size(); ++i)
    {
        if (ann::text(entries[i], "type") == "seen" && ann::text(entries[i], "surface") == "popup" && closing.count(ann::text(entries[i], "id")) == 0) return i;
    }
    return std::nullopt;
}

std::vector<Json> AnnouncementsQueue::entries(const std::string& owner)
{
    std::vector<Json> out;
    for (const auto& key : store_.keys(prefix(owner)))
    {
        auto entry = getJson(store_, key);
        if (entry && entry->isObject()) out.push_back(std::move(*entry));
        // An entry that cannot be read (not JSON, not an object) is dropped: it could never be sent.
        else if (store_.get(key)) store_.remove(key);
    }
    std::sort(out.begin(), out.end(), [](const Json& a, const Json& b) {
        const auto am = a.getInt("madeMs").value_or(0);
        const auto bm = b.getInt("madeMs").value_or(0);
        return am != bm ? am < bm : ann::text(a, "entryId") < ann::text(b, "entryId");
    });
    return out;
}

std::set<std::string> AnnouncementsQueue::closing(const std::string& owner)
{
    std::set<std::string> ids;
    for (const auto& e : entries(owner))
    {
        const auto type = ann::text(e, "type");
        if (type == "close" || type == "click") ids.insert(ann::text(e, "id"));
    }
    return ids;
}

void AnnouncementsQueue::save(const std::string& owner, const Json& entry)
{
    putJson(store_, prefix(owner) + ann::text(entry, "entryId"), entry);
}

void AnnouncementsQueue::remove(const std::string& owner, const std::string& entryId)
{
    store_.remove(prefix(owner) + entryId);
}

SharedLock AnnouncementsQueue::lockSend(const std::string& owner)
{
    return NamedLocks::take(prefix(owner) + "send", store_);
}

std::int64_t AnnouncementsQueue::nextMadeMs(std::int64_t now)
{
    // Strictly growing on this device: two events of one millisecond keep the order they were made in.
    std::lock_guard<std::mutex> state(mutex_);
    lastMade_ = (std::max)(now, lastMade_ + 1);
    return lastMade_;
}

void AnnouncementsQueue::add(const std::string& owner, const std::string& id, const std::string& type, const std::string& surface,
    const std::string& impressionId, std::int64_t at, std::optional<std::int64_t> seenAt)
{
    const auto ticket = tickets_.ticketOf(owner, id);
    if (!ticket)
    {
        deps_.log("announcements: " + type + " of " + id + " not kept: the SDK has no ticket for it");
        return;
    }
    const auto madeAt = timing_.wall();
    const auto consent = deps_.consent();
    Json made = Json::object();
    made["owner"] = owner;
    made["id"] = id;
    made["ticket"] = *ticket;
    made["type"] = type;
    made["surface"] = surface;
    made["impressionId"] = impressionId;
    made["at"] = at;
    made["seenAt"] = seenAt ? Json(*seenAt) : Json();
    made["statsAllowed"] = consent.first;
    made["consentVersion"] = consent.second ? Json(*consent.second) : Json();
    made["platform"] = wire_.platform();
    made["build"] = wire_.build();
    made["deferredUntil"] = Json();
    // What the host is asked (the clock, the log) is asked outside the queue's lock.
    std::optional<std::string> full;
    {
        const auto lock = NamedLocks::take(prefix(owner) + "lock", store_);
        auto list = entries(owner);
        for (auto& e : list)
        {
            const bool same = ann::text(e, "id") == id && ann::text(e, "type") == type && ann::text(e, "surface") == surface && ann::text(e, "platform") == wire_.platform()
                && ann::text(e, "build") == wire_.build() && ann::truth(e, "statsAllowed") == consent.first && e["consentVersion"] == made["consentVersion"]
                && ann::text(e, "ticket") == *ticket;
            if (!same) continue;
            if (type == "seen" && at < e.getInt("at").value_or(at))
            {
                e["at"] = at;
                save(owner, e);
            }
            return;
        }
        if (list.size() >= capacity)
        {
            const auto lose = droppable(list);
            if (!lose) full = "announcements: the event queue is full of closes and clicks; " + type + " of " + id + " was not kept";
            else remove(owner, ann::text(list[*lose], "entryId"));
        }
        if (!full)
        {
            made["madeMs"] = nextMadeMs(madeAt);
            made["entryId"] = uuidV7();
            save(owner, made);
        }
    }
    if (full)
    {
        deps_.log(*full);
        return;
    }
    if (deps_.sendSoon) deps_.sendSoon();
}

void AnnouncementsQueue::move(const std::string& from, const std::string& to)
{
    const auto& first = from < to ? from : to;
    const auto& second = from < to ? to : from;
    const auto lockFirst = NamedLocks::take(prefix(first) + "lock", store_);
    const auto lockSecond = NamedLocks::take(prefix(second) + "lock", store_);
    const auto source = entries(from);
    if (source.empty()) return;
    std::set<std::string> held;
    for (const auto& e : entries(to)) held.insert(ann::text(e, "entryId"));
    for (auto e : source)
    {
        if (held.count(ann::text(e, "entryId")) > 0) continue;
        e["owner"] = to;
        if (!e["mergedFrom"].isString()) e["mergedFrom"] = from;
        save(to, e);
    }
    auto all = entries(to);
    while (all.size() > capacity)
    {
        const auto lose = droppable(all);
        if (!lose) break;
        remove(to, ann::text(all[*lose], "entryId"));
        all.erase(all.begin() + static_cast<std::ptrdiff_t>(*lose));
    }
    for (const auto& e : source) remove(from, ann::text(e, "entryId"));
}

void AnnouncementsQueue::drop(const std::string& owner)
{
    removeUnder(store_, prefix(owner));
}
}  // namespace krtu::detail
