#include "AnnouncementsInboxReads.h"

#include <algorithm>

namespace krtu::detail
{
AnnouncementsInboxReads::AnnouncementsInboxReads(Api& api, AnnouncementsCopies& copies, AnnouncementsModule& module, AnnouncementsTickets& tickets,
    AnnouncementsBadges& badges, AnnouncementsTiming& timing, const AnnouncementsWire& wire, Deps deps)
    : api_(api), copies_(copies), module_(module), tickets_(tickets), badges_(badges), timing_(timing), wire_(wire), deps_(std::move(deps))
{
}

void AnnouncementsInboxReads::recordView(const std::string& owner, const std::string& id, const AnnouncementView& view)
{
    std::lock_guard<std::mutex> lock(mutex_);
    views_[id] = std::make_pair(owner, view);
}

std::optional<AnnouncementView> AnnouncementsInboxReads::viewOf(const std::string& owner, const std::string& id)
{
    std::lock_guard<std::mutex> lock(mutex_);
    const auto found = views_.find(id);
    if (found == views_.end() || found->second.first != owner) return std::nullopt;
    return found->second.second;
}

void AnnouncementsInboxReads::readHere(const std::string& owner, const std::vector<std::string>& ids)
{
    std::optional<int> count;
    copies_.edit(owner, [&](Json& copy) {
        if (!copy["inbox"].isObject() || !copy["inbox"]["items"].isArray()) return;
        int dropped = 0;
        for (auto& raw : copy["inbox"]["items"].items())
        {
            if (std::find(ids.begin(), ids.end(), ann::text(raw, "id")) == ids.end()) continue;
            if (!ann::truth(raw, "read")) ++dropped;
            raw["read"] = true;
            raw["closed"] = true;
        }
        const int left = (std::max)(0, ann::intOf(copy, "unreadCount", 0) - dropped);
        copy["unreadCount"] = left;
        if (dropped > 0) count = left;
    });
    if (count) badges_.lowerTo(owner, *count);
}

// ── Reads ───────────────────────────────────────────────────────────────

AnnouncementInbox AnnouncementsInboxReads::othersView()
{
    AnnouncementInbox other;
    other.unreadCount = badges_.count();
    return other;
}

AnnouncementInbox AnnouncementsInboxReads::get()
{
    const auto owner = deps_.subject();
    if (!owner || deps_.stopped() || module_.isOff()) return AnnouncementInbox{};
    copies_.loadShared();
    const auto copy = copies_.load(*owner);
    PlayerCall call;
    call.owner = *owner;
    call.query = {{"platform", wire_.platform()}, {"locale", wire_.locale()}, {"session", wire_.session()}};
    const auto sentEtag = copy["inbox"].getString("etag");
    if (sentEtag && !sentEtag->empty()) call.headers.set("if-none-match", *sentEtag);
    call.accept = {304};
    const auto ticket = module_.ticketNow();
    const auto seq = copies_.nextSeq(*owner);
    Answer answer;
    try
    {
        answer = api_.player("/v1/me/announcements/inbox", call);
    }
    catch (const Error& err)
    {
        if (err.code() == AnnouncementsModule::offCode)
        {
            module_.readSaidOff(ticket);
            return AnnouncementInbox{};
        }
        if (err.code() == "context_changed" || deps_.subject() != owner) return othersView();
        return view(*owner, copies_.load(*owner), true);
    }
    if (!module_.applies(ticket, true) || deps_.subject() != owner) return othersView();
    if (answer.status == 304) return confirmed(*owner, sentEtag, seq);
    return replaced(*owner, answer, seq);
}

AnnouncementInbox AnnouncementsInboxReads::confirmed(const std::string& owner, const std::optional<std::string>& sentEtag, std::int64_t seq)
{
    // Only the copy this request named is confirmed: a newer answer may have replaced it meanwhile.
    Json kept;
    copies_.edit(owner, [&](Json& c) {
        if (c["inbox"].isObject() && c["inbox"].getString("etag") == sentEtag && seq > c.getInt("inboxSeq").value_or(0))
        {
            c["inbox"]["validatedAt"] = timing_.serverNowMs();
            c["inboxSeq"] = seq;
        }
        kept = c;
    });
    return view(owner, kept, false);
}

AnnouncementInbox AnnouncementsInboxReads::replaced(const std::string& owner, const Answer& answer, std::int64_t seq)
{
    const Json& json = answer.body();
    copies_.takeSettings(json);
    Json fresh;
    bool badge = false;
    copies_.edit(owner, [&](Json& c) {
        // A late older answer leaves the newer copy (no withdrawn item, no old badge comes back).
        if (seq > c.getInt("inboxSeq").value_or(0))
        {
            c["inboxSeq"] = seq;
            c["inbox"] = Json::object({{"etag", answer.raw.header("etag").value_or("")}, {"items", json["items"].isArray() ? json["items"] : Json::array()},
                {"validatedAt", timing_.serverNowMs()}});
        }
        if (seq > c.getInt("unreadSeq").value_or(0))
        {
            c["unreadSeq"] = seq;
            c["unreadCount"] = ann::intOf(json, "unreadCount", 0);
            badge = true;
        }
        fresh = c;
    });
    if (badge) badges_.set(owner, ann::intOf(fresh, "unreadCount", 0));
    return view(owner, fresh, false);
}

AnnouncementInbox AnnouncementsInboxReads::view(const std::string& owner, const Json& copy, bool stale)
{
    AnnouncementInbox out;
    out.stale = stale;
    if (module_.isOff() || (stale && !deps_.moduleInConfig())) return out;
    out.unreadCount = badges_.count();
    const Json& inboxCopy = copy["inbox"];
    if (!inboxCopy.isObject()) return out;
    const auto now = timing_.serverNowMs();
    if (stale && now - inboxCopy.getInt("validatedAt").value_or(0) > static_cast<std::int64_t>(copies_.offlineDays()) * 86400000LL) return out;
    if (inboxCopy["items"].isArray())
    {
        for (const auto& raw : inboxCopy["items"].items())
        {
            auto item = ann::itemOf(raw);
            if (!item) continue;
            if (stale)
            {
                const auto until = parseTimeMs(item->inboxUntil);
                if (until && *until <= now) continue;
                item->button = ann::buttonAt(*item, now);
            }
            out.items.push_back(std::move(*item));
        }
    }
    tickets_.remember(owner, out.items);
    return out;
}
}  // namespace krtu::detail
