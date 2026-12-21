#include "AnnouncementsWindow.h"

#include <algorithm>
#include <chrono>

namespace krtu::detail
{
namespace
{
constexpr std::int64_t recordKeepSeconds = 720LL * 3600LL;
}  // namespace

AnnouncementsWindow::AnnouncementsWindow(Api& api, AnnouncementsCopies& copies, AnnouncementsModule& module, AnnouncementsTickets& tickets, AnnouncementsBadges& badges,
    AnnouncementsQueue& queue, AnnouncementsTiming& timing, const AnnouncementsWire& wire, Deps deps)
    : api_(api), copies_(copies), module_(module), tickets_(tickets), badges_(badges), queue_(queue), timing_(timing), wire_(wire), deps_(std::move(deps))
{
}

void AnnouncementsWindow::begin(const std::string& owner, const std::vector<std::string>& ids)
{
    std::lock_guard<std::mutex> lock(mutex_);
    auto& shown = launchOffered_[owner];
    for (const auto& id : ids) shown.insert(id);
    window_ = std::make_pair(owner, std::map<std::string, AnnouncementView>());
}

void AnnouncementsWindow::end()
{
    std::lock_guard<std::mutex> lock(mutex_);
    window_.reset();
}

bool AnnouncementsWindow::trySee(const std::string& owner, const std::string& id, const AnnouncementView& view)
{
    std::lock_guard<std::mutex> lock(mutex_);
    if (!window_ || window_->first != owner) window_ = std::make_pair(owner, std::map<std::string, AnnouncementView>());
    if (window_->second.count(id) > 0) return false;
    window_->second[id] = view;
    return true;
}

std::optional<AnnouncementView> AnnouncementsWindow::viewOf(const std::string& owner, const std::string& id)
{
    std::lock_guard<std::mutex> lock(mutex_);
    if (!window_ || window_->first != owner) return std::nullopt;
    const auto found = window_->second.find(id);
    return found == window_->second.end() ? std::nullopt : std::optional<AnnouncementView>(found->second);
}

// ── The launch read ─────────────────────────────────────────────────────

void AnnouncementsWindow::beginLaunchRead(const std::string& owner)
{
    auto promise = std::make_shared<std::promise<std::optional<AnnouncementPopup>>>();
    auto arrived = std::make_shared<std::atomic<std::int64_t>>(-1);
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (launchDone_ || deps_.stopped()) return;
        launchDone_ = true;
        launchOwner_ = owner;
        launchSentAt_ = timing_.monotonicMs();
        launchArrivedAt_ = arrived;
        launchAnswer_ = promise->get_future().share();
    }
    deps_.post([this, owner, promise, arrived] {
        std::optional<AnnouncementPopup> answer;
        try
        {
            answer = readPopup(owner);
        }
        catch (...)
        {
            answer.reset();
        }
        arrived->store(timing_.monotonicMs());
        promise->set_value(answer);
    });
    // A stopped worker never runs it: the answer is nothing.
    if (deps_.stopped()) quietly([&promise] { promise->set_value(std::nullopt); });
}

std::optional<AnnouncementsWindow::Launch> AnnouncementsWindow::takeLaunch(const std::string& owner)
{
    std::lock_guard<std::mutex> lock(mutex_);
    if (launchOwner_ != owner || launchUsed_ || !launchAnswer_.valid()) return std::nullopt;
    launchUsed_ = true;
    return Launch{launchAnswer_, launchArrivedAt_, launchSentAt_};
}

std::optional<AnnouncementPopup> AnnouncementsWindow::answerFor(const std::string& owner)
{
    const auto launch = takeLaunch(owner);
    if (!launch) return readPopup(owner);
    const auto came = launch->arrivedAt->load();
    // It came late, before this call: held answers are not kept; the pause reads again.
    if (came >= 0 && came - launch->sentAt > launchReadMs) return readPopup(owner);
    const auto left = launch->sentAt + launchReadMs - timing_.monotonicMs();
    if (left > 0) launch->answer.wait_for(std::chrono::milliseconds(left));
    const auto at = launch->arrivedAt->load();
    if (at >= 0 && at - launch->sentAt <= launchReadMs) return launch->answer.get();
    return std::nullopt;
}

AnnouncementPopup AnnouncementsWindow::none()
{
    AnnouncementPopup empty;
    empty.unreadCount = badges_.count();
    return empty;
}

AnnouncementPopup AnnouncementsWindow::popup()
{
    const auto owner = deps_.subject();
    if (!owner || deps_.stopped() || deps_.gateClosed() || module_.isOff()) return none();
    bool started = false;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        started = launchDone_;
    }
    // Asked before the start reached it: this call makes the launch read.
    if (!started) deps_.arrive(*owner);
    const auto answer = answerFor(*owner);
    if (!answer || deps_.gateClosed() || deps_.subject() != owner || module_.isOff()) return none();
    std::set<std::string> shown;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        const auto found = launchOffered_.find(*owner);
        if (found != launchOffered_.end()) shown = found->second;
    }
    const auto closing = queue_.closing(*owner);
    AnnouncementPopup out;
    for (const auto& page : answer->pages)
    {
        if (shown.count(page.id) == 0 && closing.count(page.id) == 0) out.pages.push_back(page);
    }
    out.more = answer->more;
    out.unreadCount = badges_.count();
    return out;
}

// ── One read ────────────────────────────────────────────────────────────

Json AnnouncementsWindow::requestBody(const Json& copy)
{
    const auto now = timing_.nowSeconds();
    const auto recentMax = static_cast<std::size_t>(copies_.recentMax());
    // The whole record goes, newest first: only past recentMax (a broken or very long offline record) is it cut.
    std::vector<std::pair<std::string, std::int64_t>> record;
    for (const auto& e : copy["offered"].members())
    {
        if (e.second.isNumber() && e.second.asInt() > now - recordKeepSeconds) record.emplace_back(e.first, e.second.asInt());
    }
    std::sort(record.begin(), record.end(), [](const auto& a, const auto& b) { return a.second > b.second; });
    if (record.size() > recentMax) record.resize(recentMax);
    Json recent = Json::array();
    for (const auto& e : record) recent.push(Json::object({{"id", e.first}, {"at", e.second}}));
    Json body = wire_.stamp(Json::object({{"platform", wire_.platform()}, {"recent", recent}}));
    const auto revision = copy["popup"].getString("revision");
    if (revision && !revision->empty()) body["knownRevision"] = *revision;
    return body;
}

AnnouncementsWindow::Kept AnnouncementsWindow::keep(const std::string& owner, const Json& json, std::int64_t seq)
{
    const bool unchanged = ann::truth(json, "unchanged");
    Kept got;
    copies_.edit(owner, [&](Json& kept) {
        if (unchanged)
        {
            if (!kept["popup"].isObject() || kept["popup"].getString("revision") != json.getString("revision")) return;
            got.pages = kept["popup"]["pages"];
            got.more = ann::truth(kept["popup"], "more");
            got.unread = ann::intOf(kept, "unreadCount", 0);
            got.badge = true;
            return;
        }
        got.pages = json["pages"].isArray() ? json["pages"] : Json::array();
        got.more = ann::truth(json, "more");
        got.newest = seq > kept.getInt("popupSeq").value_or(0);
        if (got.newest)
        {
            kept["popupSeq"] = seq;
            kept["popup"] = Json::object({{"revision", ann::text(json, "revision")}, {"pages", *got.pages}, {"more", got.more}});
            kept["nextChangeAt"] = json["nextChangeAt"];
        }
        if (seq > kept.getInt("unreadSeq").value_or(0))
        {
            kept["unreadSeq"] = seq;
            kept["unreadCount"] = ann::intOf(json, "unreadCount", 0);
            got.badge = true;
        }
        got.unread = ann::intOf(kept, "unreadCount", 0);
        // Only the ids the server says ended for good leave the record; an end this device knew may have been moved.
        if (json["recentIgnored"].isArray())
        {
            for (const auto& id : json["recentIgnored"].items())
            {
                if (id.isString()) kept["offered"].erase(id.asString());
            }
        }
        std::vector<std::string> old;
        for (const auto& e : kept["offered"].members())
        {
            if (!e.second.isNumber() || e.second.asInt() <= timing_.nowSeconds() - recordKeepSeconds) old.push_back(e.first);
        }
        for (const auto& id : old) kept["offered"].erase(id);
    });
    return got;
}

std::optional<AnnouncementPopup> AnnouncementsWindow::readPopup(const std::string& owner)
{
    if (module_.isOff()) return std::nullopt;
    copies_.loadShared();
    const auto body = requestBody(copies_.load(owner));
    const auto ticket = module_.ticketNow();
    const auto seq = copies_.nextSeq(owner);
    Json json;
    try
    {
        PlayerCall call;
        call.method = "POST";
        call.owner = owner;
        call.json = body;
        json = api_.player("/v1/me/announcements/popup", call).body();
    }
    catch (const Error& err)
    {
        if (err.code() == AnnouncementsModule::offCode) module_.readSaidOff(ticket);
        return std::nullopt;
    }
    if (!module_.applies(ticket, true)) return std::nullopt;
    copies_.takeSettings(json);
    const auto got = keep(owner, json, seq);
    if (!got.pages) return std::nullopt;
    if (got.badge) badges_.set(owner, got.unread);
    // A read that started before the copy's newest one gives the caller nothing: its pages may have been withdrawn since.
    if (!got.newest) return std::nullopt;
    AnnouncementPopup popup;
    if (got.pages->isArray())
    {
        for (const auto& raw : got.pages->items())
        {
            if (auto item = ann::itemOf(raw)) popup.pages.push_back(std::move(*item));
        }
    }
    popup.more = got.more;
    popup.unreadCount = got.unread;
    tickets_.remember(owner, popup.pages);
    return popup;
}
}  // namespace krtu::detail
