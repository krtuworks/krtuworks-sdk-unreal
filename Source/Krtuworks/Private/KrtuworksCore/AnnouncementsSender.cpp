#include "AnnouncementsSender.h"

#include <algorithm>
#include <map>

#include "AnnouncementsParse.h"

namespace krtu::detail
{
namespace
{
bool finalStatus(const std::string& status)
{
    return status == "ok" || status == "duplicate" || status == "unknown" || status == "closed";
}

Json wireOf(const Json& e)
{
    Json wire = Json::object({{"entryId", e["entryId"]}, {"id", e["id"]}, {"ticket", e["ticket"]}, {"statsAllowed", ann::truth(e, "statsAllowed")},
        {"consentVersion", e["consentVersion"]}, {"type", e["type"]}, {"surface", e["surface"]}, {"impressionId", e["impressionId"]}, {"at", e["at"]}});
    if (e["seenAt"].isNumber()) wire["seenAt"] = e["seenAt"];
    return wire;
}
}  // namespace

AnnouncementsSender::AnnouncementsSender(Api& api, AnnouncementsQueue& queue, AnnouncementsCopies& copies, AnnouncementsModule& module, AnnouncementsBadges& badges,
    AnnouncementsTiming& timing, const AnnouncementsWire& wire, std::function<std::optional<std::string>()> subject, std::function<bool()> stopped,
    std::function<void(const std::string&)> log)
    : api_(api), queue_(queue), copies_(copies), module_(module), badges_(badges), timing_(timing), wire_(wire), subject_(std::move(subject)),
      stopped_(std::move(stopped)), log_(std::move(log))
{
}

AnnouncementsFlushResult AnnouncementsSender::flush()
{
    return flushing_.run([this] {
        const auto owner = subject_();
        if (!owner || stopped_()) return AnnouncementsFlushResult{};
        copies_.loadShared();
        AnnouncementsFlushResult result;
        // What the host's log is told is told after the send lock is let go.
        std::vector<std::string> notes;
        {
            const auto lock = queue_.lockSend(*owner);
            result = sendFor(*owner, notes);
        }
        for (const auto& note : notes) log_(note);
        const auto next = nextWake(*owner);
        std::lock_guard<std::mutex> lock(mutex_);
        wakeAt_ = next;
        return result;
    });
}

std::optional<std::int64_t> AnnouncementsSender::nextWake(const std::string& owner)
{
    std::optional<std::int64_t> next;
    for (const auto& e : queue_.entries(owner))
    {
        const auto until = e.getInt("deferredUntil");
        if (until && (!next || *until < *next)) next = until;
    }
    const auto now = timing_.wall();
    std::lock_guard<std::mutex> lock(mutex_);
    if (backoffUntil_ > now && (!next || backoffUntil_ < *next)) next = backoffUntil_;
    return next;
}

bool AnnouncementsSender::due()
{
    const auto now = timing_.wall();
    std::lock_guard<std::mutex> lock(mutex_);
    return wakeAt_ && now >= *wakeAt_;
}

std::vector<Json> AnnouncementsSender::pieceOf(const std::string& owner, const std::set<std::string>& answered, std::int64_t now, int eventsMax)
{
    std::vector<Json> ready;
    for (auto& e : queue_.entries(owner))
    {
        const auto until = e.getInt("deferredUntil");
        if (answered.count(ann::text(e, "entryId")) == 0 && (!until || *until <= now)) ready.push_back(std::move(e));
    }
    // What the server refused alone goes after the rest.
    std::stable_partition(ready.begin(), ready.end(), [this](const Json& e) { return !isolation_.suspected(ann::text(e, "entryId")); });
    eventsMax = static_cast<int>((std::min)(static_cast<std::size_t>((std::max)(eventsMax, 1)), isolation_.limit()));
    std::vector<Json> piece;
    if (ready.empty()) return piece;
    const auto platform = ann::text(ready.front(), "platform");
    const auto build = ann::text(ready.front(), "build");
    for (const auto& e : ready)
    {
        if (static_cast<int>(piece.size()) >= eventsMax) break;
        if (ann::text(e, "platform") == platform && ann::text(e, "build") == build) piece.push_back(e);
    }
    return piece;
}

AnnouncementsFlushResult AnnouncementsSender::sendFor(const std::string& owner, std::vector<std::string>& notes)
{
    AnnouncementsFlushResult result;
    // An entry is sent once per flush: one the server left unanswered waits for the next.
    std::set<std::string> answered;
    while (true)
    {
        const auto now = timing_.wall();
        {
            std::lock_guard<std::mutex> lock(mutex_);
            if (now < backoffUntil_)
            {
                result.stoppedBy = "events_rate_limited";
                return result;
            }
        }
        auto piece = pieceOf(owner, answered, now, copies_.eventsMax());
        if (piece.empty()) return result;
        Json list = Json::array();
        for (const auto& e : piece) list.push(wireOf(e));
        const Json body = wire_.stamp(Json::object({{"platform", ann::text(piece.front(), "platform")}, {"build", ann::text(piece.front(), "build")}, {"events", list}}));
        const auto ticket = module_.ticketNow();
        const auto seq = copies_.nextSeq(owner);
        Json json;
        try
        {
            PlayerCall call;
            call.method = "POST";
            call.owner = owner;
            call.json = body;
            json = api_.player("/v1/me/announcements/events", call).body();
        }
        catch (const Error& err)
        {
            if (failed(err, owner, piece, answered, result, notes)) return result;
            continue;
        }
        std::vector<std::string> sentIds;
        for (const auto& e : piece) sentIds.push_back(ann::text(e, "entryId"));
        isolation_.served(sentIds);
        settle(owner, piece, json, answered, result);
        takeBadge(owner, json, ticket, seq);
    }
}

bool AnnouncementsSender::failed(const Error& err, const std::string& owner, const std::vector<Json>& piece, std::set<std::string>& answered, AnnouncementsFlushResult& result, std::vector<std::string>& notes)
{
    const auto limit = err.details().getInt("eventsMax");
    if (err.code() == "too_many_events" && limit && *limit >= 1)
    {
        // Only the piece size moves: the settings' version and values stay what the stored record holds.
        const auto size = *limit;
        copies_.saveShared([size](Json& stored) { stored["eventsMax"] = size; });
        return false;
    }
    if (err.status() == 429)
    {
        const auto until = timing_.wall() + static_cast<std::int64_t>((std::max)(1.0, err.retryAfter().value_or(60.0)) * 1000.0);
        {
            std::lock_guard<std::mutex> lock(mutex_);
            backoffUntil_ = until;
        }
        result.stoppedBy = err.code();
        return true;
    }
    if (err.status() == 500 && !err.authLayer())
    {
        // An error of the server's own: send fewer at once, what it refused alone after the others, and give that up only when it keeps taking others.
        std::vector<std::string> ids;
        for (const auto& e : piece) ids.push_back(ann::text(e, "entryId"));
        const auto verdict = isolation_.refused(ids);
        if (verdict == Refusal::GiveUp)
        {
            notes.push_back(std::string("announcements: an event refused again and again (") + err.code() + ") and dropped");
            queue_.remove(owner, ids.front());
            return false;
        }
        if (verdict == Refusal::Split) return false;
        if (verdict == Refusal::Park)
        {
            for (const auto& id : ids) answered.insert(id);
            return false;
        }
    }
    if (err.waitsForLater() || err.status() == 401 || err.code() == "account_deleted" || err.code() == "context_changed" || err.code() == "signed_out")
    {
        result.stoppedBy = err.code();
        return true;
    }
    // The piece itself was refused (a malformed body): it would block every send after it.
    notes.push_back("announcements: " + std::to_string(piece.size()) + " events refused (" + err.code() + ") and dropped");
    for (const auto& e : piece) queue_.remove(owner, ann::text(e, "entryId"));
    return false;
}

void AnnouncementsSender::settle(const std::string& owner, std::vector<Json>& piece, const Json& json, std::set<std::string>& answered, AnnouncementsFlushResult& result)
{
    std::map<std::string, std::string> statusOf;
    if (json["results"].isArray())
    {
        for (const auto& r : json["results"].items()) statusOf[ann::text(r, "entryId")] = ann::text(r, "status");
    }
    for (auto& e : piece)
    {
        const auto entryId = ann::text(e, "entryId");
        answered.insert(entryId);
        const auto found = statusOf.find(entryId);
        if (found == statusOf.end()) continue;
        if (found->second == "unknown" && e["mergedFrom"].isString() && !ann::truth(e, "unknownRetried"))
        {
            // Moved from a merged account: the server may not have followed the merge yet. Tried once more later.
            e["unknownRetried"] = true;
            e["deferredUntil"] = timing_.wall() + deferredWaitMs;
            queue_.save(owner, e);
        }
        else if (finalStatus(found->second))
        {
            queue_.remove(owner, entryId);
            if (found->second == "ok") ++result.sent;
        }
        else if (found->second == "deferred")
        {
            e["deferredUntil"] = timing_.wall() + deferredWaitMs;
            queue_.save(owner, e);
        }
    }
}

void AnnouncementsSender::takeBadge(const std::string& owner, const Json& json, const AnnouncementsModule::Ticket& ticket, std::int64_t seq)
{
    if (!json["unreadCount"].isInteger() || !module_.applies(ticket, true) || module_.isOff()) return;
    const int count = static_cast<int>(json["unreadCount"].asInt());
    bool taken = false;
    copies_.edit(owner, [&](Json& copy) {
        if (seq <= copy.getInt("unreadSeq").value_or(0)) return;
        copy["unreadSeq"] = seq;
        copy["unreadCount"] = count;
        taken = true;
    });
    if (taken) badges_.set(owner, count);
}
}  // namespace krtu::detail
