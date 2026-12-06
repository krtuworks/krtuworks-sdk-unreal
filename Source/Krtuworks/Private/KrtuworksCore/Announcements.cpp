#include "Announcements.h"

#include <algorithm>
#include <cctype>
#include <cstddef>
#include <chrono>
#include <thread>
#include <tuple>

namespace krtu
{
/// A screen's state: what it shows, which request each announcement last took, whether it is open.
struct AnnouncementScreen::State
{
    struct Entry
    {
        AnnouncementItem item;
        bool uncertain = false;
        int applied = 0;
        /// When the server last confirmed it (the SDK's monotonic clock).
        std::int64_t confirmedAt = 0;
        /// The server confirmed it on this screen at least once: a press before that waits for the screen's first check.
        bool checked = false;
    };

    std::shared_ptr<detail::AnnouncementsLife> life;
    std::string subject;
    std::string surface;
    mutable std::mutex mutex;
    /// Woken when a check decides an announcement (confirmed, uncertain or gone) or the screen stops being open.
    std::condition_variable decided;
    std::vector<Entry> entries;
    int requests = 0;
    bool open = true;
    std::optional<std::string> shown;
    std::function<void()> changed;
    std::int64_t nextRoundAt = 0;
    bool roundQueued = false;
    /// A press already gave its action: a screen gives at most one.
    bool acted = false;
    /// A sample screen over fixed announcements: no SDK behind it, nothing is asked or sent.
    bool sample = false;
    /// The screen shows an offline copy (a section opened without an answer): cleared by the first successful read.
    bool fromCopy = false;
};
}  // namespace krtu

namespace krtu::detail
{
namespace
{
constexpr const char* moduleOffCode = "module_disabled";
constexpr std::int64_t recordKeepSeconds = 720LL * 3600LL;

std::string text(const Json& raw, std::string_view key)
{
    return raw.getString(key).value_or("");
}

int intOf(const Json& raw, std::string_view key, int fallback)
{
    const auto value = raw.getNumber(key);
    return value ? static_cast<int>(*value) : fallback;
}

bool truth(const Json& raw, std::string_view key)
{
    return raw.getBool(key) == std::optional<bool>(true);
}

bool localeTag(const std::string& tag)
{
    // ^[A-Za-z]{2,3}(-[A-Za-z0-9]{1,8})*$
    std::size_t i = 0;
    while (i < tag.size() && std::isalpha(static_cast<unsigned char>(tag[i]))) ++i;
    if (i < 2 || i > 3) return false;
    while (i < tag.size())
    {
        if (tag[i] != '-') return false;
        std::size_t start = ++i;
        while (i < tag.size() && std::isalnum(static_cast<unsigned char>(tag[i]))) ++i;
        if (i - start < 1 || i - start > 8) return false;
    }
    return true;
}

Json emptyCopy()
{
    return Json::object({{"popup", nullptr}, {"inbox", nullptr}, {"unreadCount", 0}, {"nextChangeAt", nullptr}, {"offered", Json::object()}});
}

bool finalStatus(const std::string& status)
{
    return status == "ok" || status == "duplicate" || status == "unknown" || status == "closed";
}

void tell(const std::function<void()>& handler)
{
    if (handler) quietly(handler);
}
}  // namespace

// ── Life ────────────────────────────────────────────────────────────────

AnnouncementsUse::AnnouncementsUse(const std::shared_ptr<AnnouncementsLife>& life) : life_(life)
{
    if (!life_) return;
    std::lock_guard<std::mutex> lock(life_->mutex);
    if (!life_->alive) return;
    ++life_->calls;
    owner_ = life_->owner;
}

AnnouncementsUse::~AnnouncementsUse()
{
    if (!owner_) return;
    std::lock_guard<std::mutex> lock(life_->mutex);
    --life_->calls;
    life_->idle.notify_all();
}

// ── Reading the server's shapes ─────────────────────────────────────────

std::optional<AnnouncementItem> Announcements::itemOf(const Json& raw)
{
    if (!raw.isObject()) return std::nullopt;
    AnnouncementItem item;
    item.id = text(raw, "id");
    item.ticket = text(raw, "ticket");
    if (item.id.empty() || item.ticket.empty()) return std::nullopt;
    item.title = text(raw, "title");
    item.body = text(raw, "body");
    item.locale = text(raw, "locale");
    const Json& image = raw["image"];
    if (image.isObject() && !text(image, "url").empty()) item.image = AnnouncementImage{text(image, "url"), intOf(image, "width", 0), intOf(image, "height", 0)};
    const Json& button = raw["button"];
    if (button.isObject())
    {
        const auto kind = text(button, "kind");
        if ((kind == "url" || kind == "deeplink") && !text(button, "target").empty()) item.button = AnnouncementButton{text(button, "label"), kind, text(button, "target")};
    }
    item.priority = intOf(raw, "priority", 0);
    item.startsAt = text(raw, "startsAt");
    item.endsAt = text(raw, "endsAt");
    item.inboxUntil = text(raw, "inboxUntil");
    item.buttonUntil = raw.getString("buttonUntil");
    item.repeatHours = intOf(raw, "repeatHours", 24);
    item.read = truth(raw, "read");
    item.closed = truth(raw, "closed");
    item.popupEnded = truth(raw, "popupEnded");
    return item;
}

std::optional<AnnouncementButton> Announcements::buttonAt(const AnnouncementItem& item, std::int64_t nowMs)
{
    if (!item.button) return std::nullopt;
    const auto until = item.buttonUntil ? parseTimeMs(*item.buttonUntil) : std::nullopt;
    if (until && nowMs >= *until) return std::nullopt;
    return item.button;
}

std::optional<std::size_t> Announcements::droppable(const std::vector<Json>& entries)
{
    for (std::size_t i = 0; i < entries.size(); ++i)
    {
        if (text(entries[i], "type") == "offered") return i;
    }
    std::set<std::string> closing;
    for (const auto& e : entries)
    {
        const auto type = text(e, "type");
        if (type == "close" || type == "click") closing.insert(text(e, "id"));
    }
    for (std::size_t i = 0; i < entries.size(); ++i)
    {
        if (text(entries[i], "type") == "seen" && text(entries[i], "surface") == "popup" && closing.count(text(entries[i], "id")) == 0) return i;
    }
    return std::nullopt;
}

// ── Life cycle ──────────────────────────────────────────────────────────

Announcements::Announcements(const Resolved& opts, Api& api, KeyValueStore& store, Clock& clock, Deps deps)
    : opts_(opts), api_(api), store_(store), clock_(clock), deps_(std::move(deps)), life_(std::make_shared<AnnouncementsLife>())
{
    life_->owner = this;
}

Announcements::~Announcements()
{
    stop();
}

void Announcements::stop()
{
    if (stopped_.exchange(true)) return;
    for (const auto& state : screensNow())
    {
        std::lock_guard<std::mutex> lock(state->mutex);
        state->open = false;
        state->decided.notify_all();
    }
    {
        std::unique_lock<std::mutex> lock(life_->mutex);
        life_->alive = false;
        life_->idle.wait(lock, [this] { return life_->calls == 0; });
    }
    worker_.stop();
}

void Announcements::post(std::function<void()> work)
{
    if (stopped_.load()) return;
    worker_.post(std::move(work));
}

// ── Keys and the copy ───────────────────────────────────────────────────

std::string Announcements::copyKey(const std::string& owner) const
{
    return "krtu:" + opts_.clientId + ":announcements:" + owner;
}

std::string Announcements::queuePrefix(const std::string& owner) const
{
    return copyKey(owner) + ":q:";
}

std::string Announcements::sharedKey() const
{
    return "krtu:" + opts_.clientId + ":announcements-settings";
}

std::int64_t Announcements::nowSeconds() const
{
    return clock_.serverNowMs() / 1000;
}

std::int64_t Announcements::wall() const
{
    return opts_.wallClockMs ? opts_.wallClockMs() : nowMs();
}

std::int64_t Announcements::serverNowMs() const
{
    return clock_.serverNowMs();
}

std::int64_t Announcements::monotonicMs() const
{
    return clock_.monotonicMs();
}

std::optional<std::string> Announcements::subjectNow() const
{
    return deps_.subject();
}

Json Announcements::loadCopy(const std::string& owner)
{
    auto kept = getJson(store_, copyKey(owner));
    if (!kept || !kept->isObject()) return emptyCopy();
    if (!(*kept)["offered"].isObject()) (*kept)["offered"] = Json::object();
    return *kept;
}

void Announcements::editCopy(const std::string& owner, const std::function<void(Json&)>& edit)
{
    const auto lock = NamedLocks::take(copyKey(owner) + ":lock");
    auto copy = loadCopy(owner);
    edit(copy);
    putJson(store_, copyKey(owner), copy);
}

void Announcements::loadShared()
{
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (sharedLoaded_) return;
        sharedLoaded_ = true;
    }
    const auto kept = getJson(store_, sharedKey());
    if (!kept || !kept->isObject()) return;
    std::lock_guard<std::mutex> lock(mutex_);
    if (kept->getInt("settingsVersion").value_or(0) < settingsVersion_) return;
    openRefreshSeconds_ = intOf(*kept, "openRefreshSeconds", 50);
    offlineDays_ = intOf(*kept, "offlineDays", 7);
    settingsVersion_ = kept->getInt("settingsVersion").value_or(0);
    eventsMax_ = intOf(*kept, "eventsMax", 30);
    recentMax_ = intOf(*kept, "recentMax", 1000);
}

void Announcements::takeSettings(const Json& json)
{
    loadShared();
    const auto version = json["settingsVersion"].isInteger() ? json.getInt("settingsVersion") : std::nullopt;
    const int events = intOf(json, "eventsMax", 0);
    const int recent = intOf(json, "recentMax", 0);
    {
        std::lock_guard<std::mutex> lock(mutex_);
        const bool news = (version && *version > settingsVersion_) || (events >= 1 && events != eventsMax_) || (recent >= 1 && recent != recentMax_);
        if (!news) return;
    }
    saveShared([&](Json& stored) {
        if (version && *version > stored.getInt("settingsVersion").value_or(0))
        {
            stored["settingsVersion"] = *version;
            stored["openRefreshSeconds"] = (std::min)(50, (std::max)(10, intOf(json, "openRefreshSeconds", 50)));
            stored["offlineDays"] = (std::max)(1, intOf(json, "offlineDays", 7));
        }
        if (events >= 1) stored["eventsMax"] = events;
        if (recent >= 1) stored["recentMax"] = recent;
    });
}

void Announcements::saveShared(const std::function<void(Json&)>& change)
{
    const auto lock = NamedLocks::take(sharedKey() + ":lock");
    auto kept = getJson(store_, sharedKey());
    Json stored = kept && kept->isObject() ? *kept : Json::object();
    {
        std::lock_guard<std::mutex> state(mutex_);
        // The stored record is read again under the lock: the values only ever move to a larger version.
        if (stored.getInt("settingsVersion").value_or(0) < settingsVersion_)
        {
            stored["settingsVersion"] = settingsVersion_;
            stored["openRefreshSeconds"] = openRefreshSeconds_;
            stored["offlineDays"] = offlineDays_;
        }
        if (!stored["eventsMax"].isInteger()) stored["eventsMax"] = eventsMax_;
        if (!stored["recentMax"].isInteger()) stored["recentMax"] = recentMax_;
        if (!stored["openRefreshSeconds"].isInteger()) stored["openRefreshSeconds"] = openRefreshSeconds_;
        if (!stored["offlineDays"].isInteger()) stored["offlineDays"] = offlineDays_;
    }
    change(stored);
    putJson(store_, sharedKey(), stored);
    std::lock_guard<std::mutex> state(mutex_);
    settingsVersion_ = stored.getInt("settingsVersion").value_or(0);
    openRefreshSeconds_ = intOf(stored, "openRefreshSeconds", 50);
    offlineDays_ = intOf(stored, "offlineDays", 7);
    eventsMax_ = intOf(stored, "eventsMax", 30);
    recentMax_ = intOf(stored, "recentMax", 1000);
}

std::int64_t Announcements::nextSeq(const std::string& owner)
{
    std::int64_t next = 0;
    editCopy(owner, [&](Json& copy) {
        next = copy.getInt("seq").value_or(0) + 1;
        copy["seq"] = next;
    });
    return next;
}

AnnouncementSettings Announcements::settings()
{
    loadShared();
    std::lock_guard<std::mutex> lock(mutex_);
    return AnnouncementSettings{openRefreshSeconds_, offlineDays_, settingsVersion_};
}

int Announcements::refreshSeconds()
{
    std::lock_guard<std::mutex> lock(mutex_);
    return openRefreshSeconds_;
}

void Announcements::remember(const std::string& owner, const std::vector<AnnouncementItem>& items)
{
    std::lock_guard<std::mutex> lock(mutex_);
    auto& map = tickets_[owner];
    for (const auto& item : items) map[item.id] = item.ticket;
}

std::optional<std::string> Announcements::ticketOf(const std::string& owner, const std::string& id)
{
    {
        std::lock_guard<std::mutex> lock(mutex_);
        const auto found = tickets_.find(owner);
        if (found != tickets_.end())
        {
            const auto ticket = found->second.find(id);
            if (ticket != found->second.end()) return ticket->second;
        }
    }
    const auto copy = loadCopy(owner);
    for (const auto* list : {&copy["popup"]["pages"], &copy["inbox"]["items"]})
    {
        if (!list->isArray()) continue;
        for (const auto& raw : list->items())
        {
            if (text(raw, "id") == id && !text(raw, "ticket").empty()) return text(raw, "ticket");
        }
    }
    return std::nullopt;
}

// ── The module switch ───────────────────────────────────────────────────

bool Announcements::moduleOff()
{
    std::lock_guard<std::mutex> lock(mutex_);
    return offByRead_ || (moduleVerified_ && !moduleOnByConfig_);
}

Announcements::ModuleTicket Announcements::ticketNow()
{
    std::lock_guard<std::mutex> lock(mutex_);
    return ModuleTicket{moduleGeneration_, moduleVerified_};
}

bool Announcements::applies(const ModuleTicket& ticket, bool sawOn)
{
    std::lock_guard<std::mutex> lock(mutex_);
    // None from before a real change of the module's state; one sent before this run's first config read only when it agrees with it.
    if (ticket.generation != moduleGeneration_) return false;
    if (!ticket.verified && moduleVerified_) return sawOn == moduleOnByConfig_;
    return true;
}

void Announcements::configRead(bool on)
{
    bool changed = false;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        offByRead_ = false;
        if (!moduleVerified_)
        {
            // The first read of this run confirms the state: it is no change.
            moduleVerified_ = true;
            moduleOnByConfig_ = on;
        }
        else if (on != moduleOnByConfig_)
        {
            moduleOnByConfig_ = on;
            ++moduleGeneration_;
            if (!on)
            {
                for (auto& badge : unread_) badge.second = 0;
            }
            changed = true;
        }
    }
    tellUnread();
    if (!changed) return;
    for (const auto& state : screensNow())
    {
        std::function<void()> told;
        {
            std::lock_guard<std::mutex> lock(state->mutex);
            if (!state->open) continue;
            if (!on)
            {
                state->entries.clear();
                state->shown.reset();
                state->decided.notify_all();
                told = state->changed;
            }
            else state->nextRoundAt = 0;
        }
        tell(told);
    }
    // Back on: the badge and the inbox are read again in this run (no window outside a launch).
    if (on && deps_.subject()) post([this] { quietly([this] { inbox(); }); });
}

void Announcements::markOffByRead()
{
    {
        std::lock_guard<std::mutex> lock(mutex_);
        offByRead_ = true;
        for (auto& badge : unread_) badge.second = 0;
    }
    tellUnread();
    for (const auto& state : screensNow())
    {
        std::function<void()> told;
        {
            std::lock_guard<std::mutex> lock(state->mutex);
            if (!state->open) continue;
            state->entries.clear();
            state->shown.reset();
            state->decided.notify_all();
            told = state->changed;
        }
        tell(told);
    }
}

// ── The badge ───────────────────────────────────────────────────────────

int Announcements::unreadCount()
{
    const auto owner = deps_.subject();
    if (!owner || moduleOff()) return 0;
    std::lock_guard<std::mutex> lock(mutex_);
    const auto found = unread_.find(*owner);
    return found == unread_.end() ? 0 : found->second;
}

void Announcements::setChangedHandler(std::function<void(int)> handler)
{
    std::lock_guard<std::mutex> lock(handlerMutex_);
    changed_ = std::move(handler);
}

void Announcements::tellUnread()
{
    const int value = unreadCount();
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (lastTold_ == value) return;
        lastTold_ = value;
    }
    std::function<void(int)> handler;
    {
        std::lock_guard<std::mutex> lock(handlerMutex_);
        handler = changed_;
    }
    if (handler) quietly([&handler, value] { handler(value); });
}

void Announcements::setUnread(const std::string& owner, int value)
{
    {
        std::lock_guard<std::mutex> lock(mutex_);
        unread_[owner] = (std::max)(0, value);
    }
    if (deps_.subject() == owner) tellUnread();
}

// ── A player's arrival ──────────────────────────────────────────────────

void Announcements::arrive(const std::string& owner)
{
    loadShared();
    bool known = false;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        known = unread_.count(owner) > 0;
    }
    if (!known)
    {
        const auto copy = loadCopy(owner);
        std::vector<AnnouncementItem> items;
        for (const auto* list : {&copy["popup"]["pages"], &copy["inbox"]["items"]})
        {
            if (!list->isArray()) continue;
            for (const auto& raw : list->items())
            {
                if (auto item = itemOf(raw)) items.push_back(std::move(*item));
            }
        }
        remember(owner, items);
        std::lock_guard<std::mutex> lock(mutex_);
        if (unread_.count(owner) == 0) unread_[owner] = intOf(copy, "unreadCount", 0);
    }
    if (deps_.subject() == owner) tellUnread();
    auto promise = std::make_shared<std::promise<std::optional<AnnouncementPopup>>>();
    auto arrived = std::make_shared<std::atomic<std::int64_t>>(-1);
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (launchDone_ || stopped_.load()) return;
        launchDone_ = true;
        launchOwner_ = owner;
        launchSentAt_ = clock_.monotonicMs();
        launchArrivedAt_ = arrived;
        launchAnswer_ = promise->get_future().share();
    }
    post([this, owner, promise, arrived] {
        std::optional<AnnouncementPopup> answer;
        try
        {
            answer = readPopup(owner);
        }
        catch (...)
        {
            answer.reset();
        }
        arrived->store(clock_.monotonicMs());
        promise->set_value(answer);
    });
    // A stopped worker never runs it: the answer is nothing.
    if (stopped_.load()) quietly([&promise] { promise->set_value(std::nullopt); });
}

void Announcements::playerChanged()
{
    {
        std::lock_guard<std::mutex> lock(mutex_);
        window_.reset();
    }
    for (const auto& state : screensNow())
    {
        std::lock_guard<std::mutex> lock(state->mutex);
        state->open = false;
        state->decided.notify_all();
    }
    {
        std::lock_guard<std::mutex> lock(mutex_);
        screens_.clear();
    }
    tellUnread();
}

// ── Reads ───────────────────────────────────────────────────────────────

std::optional<std::string> Announcements::localeNow() const
{
    if (opts_.locale && localeTag(*opts_.locale)) return opts_.locale;
    return std::nullopt;
}

std::optional<AnnouncementPopup> Announcements::readPopup(const std::string& owner)
{
    if (moduleOff()) return std::nullopt;
    loadShared();
    const auto copy = loadCopy(owner);
    const auto now = nowSeconds();
    int recentMax = 1000;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        recentMax = recentMax_;
    }
    // The whole record goes, newest first: only past recentMax (a broken or very long offline record) is it cut.
    std::vector<std::pair<std::string, std::int64_t>> record;
    for (const auto& e : copy["offered"].members())
    {
        if (e.second.isNumber() && e.second.asInt() > now - recordKeepSeconds) record.emplace_back(e.first, e.second.asInt());
    }
    std::sort(record.begin(), record.end(), [](const auto& a, const auto& b) { return a.second > b.second; });
    if (record.size() > static_cast<std::size_t>(recentMax)) record.resize(static_cast<std::size_t>(recentMax));
    Json recent = Json::array();
    for (const auto& e : record) recent.push(Json::object({{"id", e.first}, {"at", e.second}}));
    Json body = Json::object({{"platform", opts_.platform}, {"recent", recent}});
    if (const auto locale = localeNow()) body["locale"] = *locale;
    if (const auto session = deps_.session()) body["session"] = *session;
    const auto revision = copy["popup"].getString("revision");
    if (revision && !revision->empty()) body["knownRevision"] = *revision;
    const auto ticket = ticketNow();
    const auto seq = nextSeq(owner);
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
        if (err.code() == moduleOffCode && applies(ticket, false)) markOffByRead();
        return std::nullopt;
    }
    if (!applies(ticket, true)) return std::nullopt;
    takeSettings(json);
    const bool unchanged = truth(json, "unchanged");
    std::optional<Json> pages;
    bool more = false;
    int unread = 0;
    bool badge = false;
    bool newest = true;
    editCopy(owner, [&](Json& kept) {
        if (unchanged)
        {
            if (!kept["popup"].isObject() || kept["popup"].getString("revision") != json.getString("revision")) return;
            pages = kept["popup"]["pages"];
            more = truth(kept["popup"], "more");
            unread = intOf(kept, "unreadCount", 0);
            badge = true;
            return;
        }
        pages = json["pages"].isArray() ? json["pages"] : Json::array();
        more = truth(json, "more");
        newest = seq > kept.getInt("popupSeq").value_or(0);
        if (newest)
        {
            kept["popupSeq"] = seq;
            kept["popup"] = Json::object({{"revision", text(json, "revision")}, {"pages", *pages}, {"more", more}});
            kept["nextChangeAt"] = json["nextChangeAt"];
        }
        if (seq > kept.getInt("unreadSeq").value_or(0))
        {
            kept["unreadSeq"] = seq;
            kept["unreadCount"] = intOf(json, "unreadCount", 0);
            badge = true;
        }
        unread = intOf(kept, "unreadCount", 0);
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
            if (!e.second.isNumber() || e.second.asInt() <= nowSeconds() - recordKeepSeconds) old.push_back(e.first);
        }
        for (const auto& id : old) kept["offered"].erase(id);
    });
    if (!pages) return std::nullopt;
    if (badge) setUnread(owner, unread);
    // A read that started before the copy's newest one gives the caller nothing: its pages may have been withdrawn since.
    if (!newest) return std::nullopt;
    AnnouncementPopup popup;
    if (pages->isArray())
    {
        for (const auto& raw : pages->items())
        {
            if (auto item = itemOf(raw)) popup.pages.push_back(std::move(*item));
        }
    }
    popup.more = more;
    popup.unreadCount = unread;
    remember(owner, popup.pages);
    return popup;
}

AnnouncementPopup Announcements::popup()
{
    const auto owner = deps_.subject();
    AnnouncementPopup none;
    if (!owner || stopped_.load() || deps_.gateClosed() || moduleOff())
    {
        none.unreadCount = unreadCount();
        return none;
    }
    bool started = false;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        started = launchDone_;
    }
    // Asked before the start reached it: this call makes the launch read.
    if (!started) arrive(*owner);
    std::optional<AnnouncementPopup> answer;
    bool useLaunch = false;
    std::shared_future<std::optional<AnnouncementPopup>> launch;
    std::shared_ptr<std::atomic<std::int64_t>> arrived;
    std::int64_t sentAt = 0;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (launchOwner_ == owner && !launchUsed_ && launchAnswer_.valid())
        {
            launchUsed_ = true;
            useLaunch = true;
            launch = launchAnswer_;
            arrived = launchArrivedAt_;
            sentAt = launchSentAt_;
        }
    }
    if (useLaunch)
    {
        const auto came = arrived->load();
        if (came >= 0 && came - sentAt > launchReadMs)
        {
            // It came late, before this call: held answers are not kept; the pause reads again.
            answer = readPopup(*owner);
        }
        else
        {
            const auto left = sentAt + launchReadMs - clock_.monotonicMs();
            if (left > 0) launch.wait_for(std::chrono::milliseconds(left));
            const auto at = arrived->load();
            if (at >= 0 && at - sentAt <= launchReadMs) answer = launch.get();
        }
    }
    else answer = readPopup(*owner);
    if (!answer || deps_.gateClosed() || deps_.subject() != owner || moduleOff())
    {
        none.unreadCount = unreadCount();
        return none;
    }
    std::set<std::string> shown;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        const auto found = launchOffered_.find(*owner);
        if (found != launchOffered_.end()) shown = found->second;
    }
    std::set<std::string> closing;
    for (const auto& e : entries(*owner))
    {
        const auto type = text(e, "type");
        if (type == "close" || type == "click") closing.insert(text(e, "id"));
    }
    AnnouncementPopup out;
    for (auto& page : answer->pages)
    {
        if (shown.count(page.id) == 0 && closing.count(page.id) == 0) out.pages.push_back(page);
    }
    out.more = answer->more;
    out.unreadCount = unreadCount();
    return out;
}

AnnouncementInbox Announcements::inbox()
{
    const auto owner = deps_.subject();
    if (!owner || stopped_.load() || moduleOff()) return AnnouncementInbox{};
    loadShared();
    const auto copy = loadCopy(*owner);
    PlayerCall call;
    call.owner = *owner;
    call.query = {{"platform", opts_.platform}, {"locale", localeNow()}, {"session", deps_.session()}};
    const auto sentEtag = copy["inbox"].getString("etag");
    if (sentEtag && !sentEtag->empty()) call.headers.set("if-none-match", *sentEtag);
    call.accept = {304};
    const auto ticket = ticketNow();
    const auto seq = nextSeq(*owner);
    Answer answer;
    try
    {
        answer = api_.player("/v1/me/announcements/inbox", call);
    }
    catch (const Error& err)
    {
        if (err.code() == moduleOffCode)
        {
            if (applies(ticket, false)) markOffByRead();
            return AnnouncementInbox{};
        }
        if (err.code() == "context_changed" || deps_.subject() != owner)
        {
            AnnouncementInbox other;
            other.unreadCount = unreadCount();
            return other;
        }
        return inboxView(*owner, loadCopy(*owner), true);
    }
    if (!applies(ticket, true) || deps_.subject() != owner)
    {
        AnnouncementInbox other;
        other.unreadCount = unreadCount();
        return other;
    }
    if (answer.status == 304)
    {
        // Only the copy this request named is confirmed: a newer answer may have replaced it meanwhile.
        Json kept;
        editCopy(*owner, [&](Json& c) {
            if (c["inbox"].isObject() && c["inbox"].getString("etag") == sentEtag && seq > c.getInt("inboxSeq").value_or(0))
            {
                c["inbox"]["validatedAt"] = clock_.serverNowMs();
                c["inboxSeq"] = seq;
            }
            kept = c;
        });
        return inboxView(*owner, kept, false);
    }
    const Json& json = answer.body();
    takeSettings(json);
    Json fresh;
    bool badge = false;
    editCopy(*owner, [&](Json& c) {
        // A late older answer leaves the newer copy (no withdrawn item, no old badge comes back).
        if (seq > c.getInt("inboxSeq").value_or(0))
        {
            c["inboxSeq"] = seq;
            c["inbox"] = Json::object({{"etag", answer.raw.header("etag").value_or("")}, {"items", json["items"].isArray() ? json["items"] : Json::array()},
                {"validatedAt", clock_.serverNowMs()}});
        }
        if (seq > c.getInt("unreadSeq").value_or(0))
        {
            c["unreadSeq"] = seq;
            c["unreadCount"] = intOf(json, "unreadCount", 0);
            badge = true;
        }
        fresh = c;
    });
    if (badge) setUnread(*owner, intOf(fresh, "unreadCount", 0));
    return inboxView(*owner, fresh, false);
}

AnnouncementInbox Announcements::inboxView(const std::string& owner, const Json& copy, bool stale)
{
    AnnouncementInbox view;
    view.stale = stale;
    if (moduleOff() || (stale && !deps_.moduleInConfig())) return view;
    view.unreadCount = unreadCount();
    const Json& inboxCopy = copy["inbox"];
    if (!inboxCopy.isObject()) return view;
    const auto now = clock_.serverNowMs();
    int offlineDays = 7;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        offlineDays = offlineDays_;
    }
    if (stale && now - inboxCopy.getInt("validatedAt").value_or(0) > static_cast<std::int64_t>(offlineDays) * 86400000LL) return view;
    if (inboxCopy["items"].isArray())
    {
        for (const auto& raw : inboxCopy["items"].items())
        {
            auto item = itemOf(raw);
            if (!item) continue;
            if (stale)
            {
                const auto until = parseTimeMs(item->inboxUntil);
                if (until && *until <= now) continue;
                item->button = buttonAt(*item, now);
            }
            view.items.push_back(std::move(*item));
        }
    }
    remember(owner, view.items);
    return view;
}

std::vector<AnnouncementCheck> Announcements::check(const std::vector<std::pair<std::string, std::string>>& items, std::optional<std::int64_t> timeoutMs)
{
    const auto owner = deps_.subject();
    if (!owner) throw Error("signed_out", "No player is signed in.");
    std::vector<std::tuple<std::string, std::string, std::string>> asked;
    for (const auto& item : items)
    {
        if (const auto ticket = ticketOf(*owner, item.first)) asked.emplace_back(item.first, *ticket, item.second);
    }
    return checkTickets(*owner, asked, timeoutMs, [](const std::vector<AnnouncementCheck>&) {});
}

std::vector<AnnouncementCheck> Announcements::checkTickets(const std::string& owner, const std::vector<std::tuple<std::string, std::string, std::string>>& items,
    std::optional<std::int64_t> budgetMs, const std::function<void(const std::vector<AnnouncementCheck>&)>& take)
{
    const bool bounded = budgetMs.has_value();
    const std::int64_t deadline = bounded ? clock_.monotonicMs() + budgetMs.value_or(0) : 0;
    std::vector<AnnouncementCheck> out;
    std::vector<std::tuple<std::string, std::string, std::string>> rest = items;
    const auto ticket = ticketNow();
    while (!rest.empty())
    {
        if (moduleOff()) break;
        if (bounded && clock_.monotonicMs() >= deadline) break;
        std::size_t size = 0;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            size = (std::min)(maxItems_, rest.size());
        }
        Json list = Json::array();
        for (std::size_t i = 0; i < size; ++i)
        {
            list.push(Json::object({{"id", std::get<0>(rest[i])}, {"ticket", std::get<1>(rest[i])}, {"surface", std::get<2>(rest[i])}}));
        }
        Json body = Json::object({{"platform", opts_.platform}, {"items", list}});
        if (const auto locale = localeNow()) body["locale"] = *locale;
        if (const auto session = deps_.session()) body["session"] = *session;
        Json json;
        try
        {
            PlayerCall call;
            call.method = "POST";
            call.owner = owner;
            call.json = body;
            json = api_.player("/v1/me/announcements/check", call).body();
        }
        catch (const Error& err)
        {
            const auto limit = err.details().getInt("maxItems");
            if (err.code() == "too_many_items" && limit && *limit >= 1)
            {
                // The limit fell: the rest goes in smaller pieces, in this same round.
                std::lock_guard<std::mutex> lock(mutex_);
                maxItems_ = static_cast<std::size_t>(*limit);
                continue;
            }
            if (err.code() == moduleOffCode && applies(ticket, false)) markOffByRead();
            break;
        }
        // A synchronous call cannot be cut short: an answer past the budget is not taken, its items stay unconfirmed.
        if (bounded && clock_.monotonicMs() > deadline) break;
        if (!applies(ticket, true)) break;
        takeSettings(json);
        std::vector<AnnouncementCheck> results;
        if (json["items"].isArray())
        {
            for (const auto& r : json["items"].items())
            {
                AnnouncementCheck result;
                result.id = text(r, "id");
                result.surface = text(r, "surface") == "inbox" ? "inbox" : "popup";
                result.state = text(r, "state");
                if (result.state == "visible") result.item = itemOf(r["item"]);
                results.push_back(std::move(result));
            }
        }
        std::vector<AnnouncementItem> fresh;
        for (const auto& r : results)
        {
            if (r.item) fresh.push_back(*r.item);
        }
        remember(owner, fresh);
        out.insert(out.end(), results.begin(), results.end());
        take(results);
        rest.erase(rest.begin(), rest.begin() + static_cast<std::ptrdiff_t>(size));
    }
    return out;
}

// ── Screens ─────────────────────────────────────────────────────────────

std::vector<std::shared_ptr<AnnouncementScreen::State>> Announcements::screensNow()
{
    std::lock_guard<std::mutex> lock(mutex_);
    std::vector<std::shared_ptr<AnnouncementScreen::State>> out;
    for (const auto& weak : screens_)
    {
        if (auto state = weak.lock()) out.push_back(std::move(state));
    }
    return out;
}

void Announcements::screenClosed(const AnnouncementScreen::State* state)
{
    std::lock_guard<std::mutex> lock(mutex_);
    screens_.erase(std::remove_if(screens_.begin(), screens_.end(), [state](const auto& weak) {
        const auto held = weak.lock();
        return !held || held.get() == state;
    }), screens_.end());
}

AnnouncementScreen Announcements::openScreen(const std::string& surface, const std::vector<AnnouncementItem>& items, bool stale)
{
    const auto owner = deps_.subject();
    if (!owner) throw Error("signed_out", "No player is signed in.");
    auto state = std::make_shared<AnnouncementScreen::State>();
    state->life = life_;
    state->subject = *owner;
    state->surface = surface;
    const auto now = clock_.monotonicMs();
    for (const auto& item : items) state->entries.push_back(AnnouncementScreen::State::Entry{item, stale, 0, now, false});
    state->fromCopy = stale;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        screens_.push_back(state);
    }
    return AnnouncementScreen(state);
}

AnnouncementScreen Announcements::openWindow(const std::vector<AnnouncementItem>& pages, bool markFirstSeen)
{
    auto screen = openScreen("popup", pages, false);
    std::vector<std::string> ids;
    for (const auto& page : pages) ids.push_back(page.id);
    quietly([this, &ids] { markOffered(ids); });
    if (!pages.empty() && markFirstSeen) screen.show(pages.front().id);
    // The first round at once (a page withdrawn while the read was on its way leaves within it).
    post([screen]() mutable { quietly([&screen] { screen.round(); }); });
    return screen;
}

AnnouncementScreen Announcements::openInbox(const std::vector<AnnouncementItem>& items, bool stale)
{
    auto screen = openScreen("inbox", items, stale);
    if (!stale) post([screen]() mutable { quietly([&screen] { screen.round(); }); });
    return screen;
}

void Announcements::tick()
{
    const auto now = clock_.monotonicMs();
    for (const auto& state : screensNow())
    {
        {
            std::lock_guard<std::mutex> lock(state->mutex);
            if (!state->open || state->roundQueued || now < state->nextRoundAt) continue;
            state->roundQueued = true;
        }
        AnnouncementScreen screen(state);
        post([screen]() mutable { quietly([&screen] { screen.round(); }); });
    }
}

void Announcements::foreground()
{
    for (const auto& state : screensNow())
    {
        if (state->surface != "inbox") continue;
        std::weak_ptr<AnnouncementScreen::State> weak = state;
        post([this, weak] {
            quietly([this, &weak] {
                const auto fresh = inbox();
                const auto held = weak.lock();
                if (!held || fresh.stale) return;
                std::function<void()> told;
                {
                    std::lock_guard<std::mutex> lock(held->mutex);
                    if (!held->open) return;
                    held->fromCopy = false;
                    const int request = ++held->requests;
                    held->entries.clear();
                    for (const auto& item : fresh.items) held->entries.push_back(AnnouncementScreen::State::Entry{item, false, request, monotonicMs(), false});
                    held->nextRoundAt = 0;
                    if (held->shown && std::none_of(held->entries.begin(), held->entries.end(), [&](const auto& e) { return e.item.id == *held->shown; })) held->shown.reset();
                    told = held->changed;
                }
                tell(told);
            });
        });
    }
}

// ── Events ──────────────────────────────────────────────────────────────

void Announcements::beginWindow(const std::string& owner, const std::vector<std::string>& ids)
{
    std::lock_guard<std::mutex> lock(mutex_);
    auto& shown = launchOffered_[owner];
    for (const auto& id : ids) shown.insert(id);
    window_ = std::make_pair(owner, std::map<std::string, View>());
}

void Announcements::markOffered(const std::vector<std::string>& ids)
{
    const auto owner = deps_.subject();
    if (!owner) return;
    const auto now = nowSeconds();
    beginWindow(*owner, ids);
    editCopy(*owner, [&](Json& copy) {
        for (const auto& id : ids) copy["offered"][id] = now;
    });
    for (const auto& id : ids) queue(*owner, id, "offered", "popup", uuidV4(), now, std::nullopt);
}

void Announcements::markSeen(const std::string& id, const std::string& surface)
{
    const auto owner = deps_.subject();
    if (!owner) return;
    const auto now = nowSeconds();
    const auto impression = uuidV4();
    if (surface == "popup")
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (!window_ || window_->first != *owner) window_ = std::make_pair(*owner, std::map<std::string, View>());
        if (window_->second.count(id) > 0) return;
        window_->second[id] = View{impression, now};
    }
    else
    {
        {
            std::lock_guard<std::mutex> lock(mutex_);
            inboxViews_[id] = std::make_pair(*owner, View{impression, now});
        }
        readHere(*owner, {id});
    }
    queue(*owner, id, "seen", surface, impression, now, std::nullopt);
}

void Announcements::click(const std::string& id, const std::string& surface)
{
    const auto owner = deps_.subject();
    if (!owner) return;
    const auto now = nowSeconds();
    const auto view = viewOf(*owner, id, surface).value_or(View{uuidV4(), now});
    readHere(*owner, {id});
    queue(*owner, id, "click", surface, view.impressionId, now, view.seenAt);
}

void Announcements::close(const std::vector<std::string>& ids, const std::string& surface)
{
    const auto owner = deps_.subject();
    if (!owner) return;
    const auto now = nowSeconds();
    std::vector<std::pair<std::string, View>> closing;
    for (const auto& id : ids)
    {
        if (const auto view = viewOf(*owner, id, surface)) closing.emplace_back(id, *view);
    }
    if (surface == "popup")
    {
        std::lock_guard<std::mutex> lock(mutex_);
        window_.reset();
    }
    if (closing.empty()) return;
    std::vector<std::string> closed;
    for (const auto& c : closing) closed.push_back(c.first);
    readHere(*owner, closed);
    for (const auto& c : closing) queue(*owner, c.first, "close", surface, c.second.impressionId, now, c.second.seenAt);
}

std::optional<Announcements::View> Announcements::viewOf(const std::string& owner, const std::string& id, const std::string& surface)
{
    std::lock_guard<std::mutex> lock(mutex_);
    if (surface == "popup")
    {
        if (!window_ || window_->first != owner) return std::nullopt;
        const auto found = window_->second.find(id);
        return found == window_->second.end() ? std::nullopt : std::optional<View>(found->second);
    }
    const auto found = inboxViews_.find(id);
    if (found == inboxViews_.end() || found->second.first != owner) return std::nullopt;
    return found->second.second;
}

void Announcements::readHere(const std::string& owner, const std::vector<std::string>& ids)
{
    std::optional<int> count;
    editCopy(owner, [&](Json& copy) {
        if (!copy["inbox"].isObject() || !copy["inbox"]["items"].isArray()) return;
        int dropped = 0;
        for (auto& raw : copy["inbox"]["items"].items())
        {
            if (std::find(ids.begin(), ids.end(), text(raw, "id")) == ids.end()) continue;
            if (!truth(raw, "read")) ++dropped;
            raw["read"] = true;
            raw["closed"] = true;
        }
        const int left = (std::max)(0, intOf(copy, "unreadCount", 0) - dropped);
        copy["unreadCount"] = left;
        if (dropped > 0) count = left;
    });
    if (!count) return;
    int current = *count;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        const auto found = unread_.find(owner);
        if (found != unread_.end()) current = found->second;
    }
    setUnread(owner, (std::min)(*count, current));
}

std::vector<Json> Announcements::entries(const std::string& owner)
{
    std::vector<Json> out;
    for (const auto& key : store_.keys(queuePrefix(owner)))
    {
        auto entry = getJson(store_, key);
        if (entry && entry->isObject()) out.push_back(std::move(*entry));
    }
    std::sort(out.begin(), out.end(), [](const Json& a, const Json& b) {
        const auto am = a.getInt("madeMs").value_or(0);
        const auto bm = b.getInt("madeMs").value_or(0);
        return am != bm ? am < bm : text(a, "entryId") < text(b, "entryId");
    });
    return out;
}

int Announcements::waiting()
{
    const auto owner = deps_.subject();
    return owner ? static_cast<int>(entries(*owner).size()) : 0;
}

void Announcements::queue(const std::string& owner, const std::string& id, const std::string& type, const std::string& surface,
    const std::string& impressionId, std::int64_t at, std::optional<std::int64_t> seenAt)
{
    const auto ticket = ticketOf(owner, id);
    if (!ticket)
    {
        deps_.log("announcements: " + type + " of " + id + " not kept: the SDK has no ticket for it");
        return;
    }
    const auto consent = deps_.consent();
    Json made = Json::object({{"owner", owner}, {"id", id}, {"ticket", *ticket}, {"type", type}, {"surface", surface}, {"impressionId", impressionId},
        {"at", at}, {"seenAt", seenAt ? Json(*seenAt) : Json()}, {"statsAllowed", consent.first},
        {"consentVersion", consent.second ? Json(*consent.second) : Json()}, {"platform", opts_.platform}, {"build", opts_.build}, {"deferredUntil", nullptr}});
    {
        const auto lock = NamedLocks::take(queuePrefix(owner) + "lock");
        auto list = entries(owner);
        for (auto& e : list)
        {
            const bool same = text(e, "id") == id && text(e, "type") == type && text(e, "surface") == surface && text(e, "platform") == opts_.platform
                && text(e, "build") == opts_.build && truth(e, "statsAllowed") == consent.first && e["consentVersion"] == made["consentVersion"]
                && text(e, "ticket") == *ticket;
            if (!same) continue;
            if (type == "seen" && at < e.getInt("at").value_or(at))
            {
                e["at"] = at;
                putJson(store_, queuePrefix(owner) + text(e, "entryId"), e);
            }
            return;
        }
        if (list.size() >= queueMax)
        {
            const auto lose = droppable(list);
            if (!lose)
            {
                deps_.log("announcements: the event queue is full of closes and clicks; " + type + " of " + id + " was not kept");
                return;
            }
            store_.remove(queuePrefix(owner) + text(list[*lose], "entryId"));
        }
        {
            // Strictly growing on this device: two events of one millisecond keep the order they were made in.
            std::lock_guard<std::mutex> state(mutex_);
            lastMade_ = (std::max)(wall(), lastMade_ + 1);
            made["madeMs"] = lastMade_;
        }
        const auto entryId = uuidV7();
        made["entryId"] = entryId;
        putJson(store_, queuePrefix(owner) + entryId, made);
    }
    if (deps_.sendSoon) deps_.sendSoon();
}

AnnouncementsFlushResult Announcements::flush()
{
    return flushing_.run([this] {
        const auto owner = deps_.subject();
        if (!owner || stopped_.load()) return AnnouncementsFlushResult{};
        loadShared();
        AnnouncementsFlushResult result;
        {
            const auto lock = NamedLocks::take(queuePrefix(*owner) + "send");
            result = sendFor(*owner);
        }
        std::optional<std::int64_t> next;
        for (const auto& e : entries(*owner))
        {
            const auto until = e.getInt("deferredUntil");
            if (until && (!next || *until < *next)) next = until;
        }
        std::lock_guard<std::mutex> lock(mutex_);
        if (backoffUntil_ > wall() && (!next || backoffUntil_ < *next)) next = backoffUntil_;
        wakeAt_ = next;
        return result;
    });
}

bool Announcements::due()
{
    std::lock_guard<std::mutex> lock(mutex_);
    return wakeAt_ && wall() >= *wakeAt_;
}

AnnouncementsFlushResult Announcements::sendFor(const std::string& owner)
{
    AnnouncementsFlushResult result;
    // An entry is sent once per flush: one the server left unanswered waits for the next.
    std::set<std::string> answered;
    while (true)
    {
        const auto now = wall();
        int eventsMax = 30;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            if (now < backoffUntil_)
            {
                result.stoppedBy = "events_rate_limited";
                return result;
            }
            eventsMax = eventsMax_;
        }
        std::vector<Json> ready;
        for (auto& e : entries(owner))
        {
            const auto until = e.getInt("deferredUntil");
            if (answered.count(text(e, "entryId")) == 0 && (!until || *until <= now)) ready.push_back(std::move(e));
        }
        if (ready.empty()) return result;
        const auto platform = text(ready.front(), "platform");
        const auto build = text(ready.front(), "build");
        std::vector<Json> piece;
        for (const auto& e : ready)
        {
            if (static_cast<int>(piece.size()) >= eventsMax) break;
            if (text(e, "platform") == platform && text(e, "build") == build) piece.push_back(e);
        }
        Json list = Json::array();
        for (const auto& e : piece)
        {
            Json wire = Json::object({{"entryId", e["entryId"]}, {"id", e["id"]}, {"ticket", e["ticket"]}, {"statsAllowed", truth(e, "statsAllowed")},
                {"consentVersion", e["consentVersion"]}, {"type", e["type"]}, {"surface", e["surface"]}, {"impressionId", e["impressionId"]}, {"at", e["at"]}});
            if (e["seenAt"].isNumber()) wire["seenAt"] = e["seenAt"];
            list.push(std::move(wire));
        }
        Json body = Json::object({{"platform", platform}, {"build", build}, {"events", list}});
        if (const auto locale = localeNow()) body["locale"] = *locale;
        if (const auto session = deps_.session()) body["session"] = *session;
        const auto ticket = ticketNow();
        const auto seq = nextSeq(owner);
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
            const auto limit = err.details().getInt("eventsMax");
            if (err.code() == "too_many_events" && limit && *limit >= 1)
            {
                // Only the piece size moves: the settings' version and values stay what the stored record holds.
                const auto size = *limit;
                saveShared([size](Json& stored) { stored["eventsMax"] = size; });
                continue;
            }
            if (err.status() == 429)
            {
                std::lock_guard<std::mutex> lock(mutex_);
                backoffUntil_ = wall() + static_cast<std::int64_t>((std::max)(1.0, err.retryAfter().value_or(60.0)) * 1000.0);
                result.stoppedBy = err.code();
                return result;
            }
            if (err.waitsForLater() || err.status() == 401 || err.code() == "account_deleted" || err.code() == "context_changed" || err.code() == "signed_out")
            {
                result.stoppedBy = err.code();
                return result;
            }
            // The piece itself was refused (a malformed body): it would block every send after it.
            deps_.log("announcements: " + std::to_string(piece.size()) + " events refused (" + err.code() + ") and dropped");
            for (const auto& e : piece) store_.remove(queuePrefix(owner) + text(e, "entryId"));
            continue;
        }
        std::map<std::string, std::string> statusOf;
        if (json["results"].isArray())
        {
            for (const auto& r : json["results"].items()) statusOf[text(r, "entryId")] = text(r, "status");
        }
        for (auto& e : piece)
        {
            const auto entryId = text(e, "entryId");
            answered.insert(entryId);
            const auto found = statusOf.find(entryId);
            if (found == statusOf.end()) continue;
            if (found->second == "unknown" && e["mergedFrom"].isString() && !truth(e, "unknownRetried"))
            {
                // Moved from a merged account: the server may not have followed the merge yet. Tried once more later.
                e["unknownRetried"] = true;
                e["deferredUntil"] = wall() + deferredWaitMs;
                putJson(store_, queuePrefix(owner) + entryId, e);
            }
            else if (finalStatus(found->second))
            {
                store_.remove(queuePrefix(owner) + entryId);
                if (found->second == "ok") ++result.sent;
            }
            else if (found->second == "deferred")
            {
                e["deferredUntil"] = wall() + deferredWaitMs;
                putJson(store_, queuePrefix(owner) + entryId, e);
            }
        }
        if (json["unreadCount"].isInteger() && applies(ticket, true) && !moduleOff())
        {
            const int count = static_cast<int>(json["unreadCount"].asInt());
            bool taken = false;
            editCopy(owner, [&](Json& copy) {
                if (seq <= copy.getInt("unreadSeq").value_or(0)) return;
                copy["unreadSeq"] = seq;
                copy["unreadCount"] = count;
                taken = true;
            });
            if (taken) setUnread(owner, count);
        }
    }
}

// ── Owners ──────────────────────────────────────────────────────────────

void Announcements::move(const std::string& from, const std::string& to)
{
    if (from == to) return;
    {
        const auto& first = from < to ? from : to;
        const auto& second = from < to ? to : from;
        const auto lockFirst = NamedLocks::take(queuePrefix(first) + "lock");
        const auto lockSecond = NamedLocks::take(queuePrefix(second) + "lock");
        const auto source = entries(from);
        if (!source.empty())
        {
            std::set<std::string> held;
            for (const auto& e : entries(to)) held.insert(text(e, "entryId"));
            for (auto e : source)
            {
                if (held.count(text(e, "entryId")) > 0) continue;
                e["owner"] = to;
                if (!e["mergedFrom"].isString()) e["mergedFrom"] = from;
                putJson(store_, queuePrefix(to) + text(e, "entryId"), e);
            }
            auto all = entries(to);
            while (all.size() > queueMax)
            {
                const auto lose = droppable(all);
                if (!lose) break;
                store_.remove(queuePrefix(to) + text(all[*lose], "entryId"));
                all.erase(all.begin() + static_cast<std::ptrdiff_t>(*lose));
            }
            for (const auto& e : source) store_.remove(queuePrefix(from) + text(e, "entryId"));
        }
    }
    // This device's record is the device's: the merged account's entries hold pages back for the player too.
    const auto old = getJson(store_, copyKey(from));
    if (!old || !old->isObject()) return;
    editCopy(to, [&](Json& copy) {
        if (!(*old)["offered"].isObject()) return;
        for (const auto& e : (*old)["offered"].members())
        {
            if (!e.second.isNumber()) continue;
            const auto here = copy["offered"].getInt(e.first).value_or(0);
            copy["offered"][e.first] = (std::max)(here, e.second.asInt());
        }
    });
    store_.remove(copyKey(from));
}

void Announcements::drop(const std::string& owner)
{
    for (const auto& key : store_.keys(queuePrefix(owner))) store_.remove(key);
    store_.remove(copyKey(owner));
    std::lock_guard<std::mutex> lock(mutex_);
    unread_.erase(owner);
}
}  // namespace krtu::detail

// ── The screen handle ───────────────────────────────────────────────────

namespace krtu
{
using detail::Announcements;
using detail::AnnouncementsUse;

AnnouncementScreen::AnnouncementScreen(std::shared_ptr<State> state) : state_(std::move(state)) {}

std::string AnnouncementScreen::surface() const
{
    return state_->surface;
}

std::vector<AnnouncementItem> AnnouncementScreen::items() const
{
    std::lock_guard<std::mutex> lock(state_->mutex);
    std::vector<AnnouncementItem> out;
    for (const auto& e : state_->entries) out.push_back(e.item);
    return out;
}

bool AnnouncementScreen::isOpen() const
{
    std::lock_guard<std::mutex> lock(state_->mutex);
    return state_->open;
}

std::optional<std::string> AnnouncementScreen::current() const
{
    std::lock_guard<std::mutex> lock(state_->mutex);
    return state_->shown;
}

AnnouncementScreen AnnouncementScreen::sample(const std::string& surface, const std::vector<AnnouncementItem>& items, bool stale)
{
    auto state = std::make_shared<State>();
    state->surface = surface;
    state->sample = true;
    for (const auto& item : items) state->entries.push_back(State::Entry{item, stale, 0, 0, true});
    state->fromCopy = stale;
    if (surface == "popup" && !items.empty()) state->shown = items.front().id;
    return AnnouncementScreen(state);
}

bool AnnouncementScreen::uncertain(const std::string& id) const
{
    if (state_->sample)
    {
        std::lock_guard<std::mutex> lock(state_->mutex);
        for (const auto& e : state_->entries)
        {
            if (e.item.id == id) return e.uncertain;
        }
        return false;
    }
    AnnouncementsUse use(state_->life);
    const auto now = use ? use->monotonicMs() : 0;
    std::lock_guard<std::mutex> lock(state_->mutex);
    for (const auto& e : state_->entries)
    {
        if (e.item.id == id) return e.uncertain || !use || (e.checked && now - e.confirmedAt > Announcements::confirmedForMs);
    }
    return false;
}

std::optional<AnnouncementButton> AnnouncementScreen::button(const std::string& id) const
{
    if (uncertain(id)) return std::nullopt;
    if (state_->sample)
    {
        std::lock_guard<std::mutex> lock(state_->mutex);
        for (const auto& e : state_->entries)
        {
            if (e.item.id == id) return e.item.button;
        }
        return std::nullopt;
    }
    AnnouncementsUse use(state_->life);
    if (!use) return std::nullopt;
    std::optional<AnnouncementItem> item;
    {
        std::lock_guard<std::mutex> lock(state_->mutex);
        for (const auto& e : state_->entries)
        {
            if (e.item.id == id) item = e.item;
        }
    }
    return item ? Announcements::buttonAt(*item, use->serverNowMs()) : std::nullopt;
}

bool AnnouncementScreen::confirmed(const std::string& id) const
{
    std::lock_guard<std::mutex> lock(state_->mutex);
    for (const auto& e : state_->entries)
    {
        if (e.item.id == id) return e.checked;
    }
    return false;
}

void AnnouncementScreen::setChangedHandler(std::function<void()> handler)
{
    std::lock_guard<std::mutex> lock(state_->mutex);
    state_->changed = std::move(handler);
}

bool AnnouncementScreen::stale() const
{
    std::lock_guard<std::mutex> lock(state_->mutex);
    return state_->fromCopy;
}

void AnnouncementScreen::show(std::nullopt_t)
{
    // The player left it (back to the list): a press still waiting for its answer opens nothing.
    std::lock_guard<std::mutex> lock(state_->mutex);
    if (state_->open) state_->shown.reset();
}

void AnnouncementScreen::show(const std::string& id)
{
    {
        std::lock_guard<std::mutex> lock(state_->mutex);
        if (!state_->open || std::none_of(state_->entries.begin(), state_->entries.end(), [&](const auto& e) { return e.item.id == id; })) return;
        state_->shown = id;
    }
    AnnouncementsUse use(state_->life);
    if (use) detail::quietly([&] { use->markSeen(id, state_->surface); });
}

namespace
{
/// Takes one check answer into the screen when it is newer than what the announcement last took.
void applyCheck(const std::shared_ptr<AnnouncementScreen::State>& state, const AnnouncementCheck& result, int request, std::int64_t now)
{
    std::function<void()> told;
    {
        std::lock_guard<std::mutex> lock(state->mutex);
        if (!state->open) return;
        auto entry = std::find_if(state->entries.begin(), state->entries.end(), [&](const auto& e) { return e.item.id == result.id; });
        if (entry == state->entries.end() || request <= entry->applied) return;
        entry->applied = request;
        if (result.state == "visible" && result.item)
        {
            entry->item = *result.item;
            entry->uncertain = false;
            entry->confirmedAt = now;
            entry->checked = true;
        }
        else if (result.state == "deferred")
        {
            entry->uncertain = true;
        }
        else
        {
            if (state->shown == result.id) state->shown.reset();
            state->entries.erase(entry);
        }
        state->decided.notify_all();
        told = state->changed;
    }
    if (told) detail::quietly(told);
}
}  // namespace

std::optional<AnnouncementAction> AnnouncementScreen::press(const std::string& id)
{
    if (state_->sample)
    {
        std::lock_guard<std::mutex> lock(state_->mutex);
        const auto entry = std::find_if(state_->entries.begin(), state_->entries.end(), [&](const auto& e) { return e.item.id == id; });
        if (!state_->open || state_->acted || entry == state_->entries.end() || entry->uncertain || !entry->item.button) return std::nullopt;
        state_->acted = true;
        state_->open = false;
        state_->decided.notify_all();
        return AnnouncementAction{id, entry->item.button->kind, entry->item.button->target};
    }
    AnnouncementsUse use(state_->life);
    if (!use) return std::nullopt;
    const auto live = [&](State::Entry*& found) {
        found = nullptr;
        for (auto& e : state_->entries)
        {
            if (e.item.id == id) found = &e;
        }
        return state_->open && !state_->acted && found != nullptr;
    };
    State::Entry* entry = nullptr;
    bool checked = false;
    {
        std::lock_guard<std::mutex> lock(state_->mutex);
        if (!live(entry)) return std::nullopt;
        checked = entry->checked;
    }
    if (!button(id)) return std::nullopt;
    if (!checked)
    {
        // The window's first check has not decided this announcement yet: wait for it (it may take the announcement away).
        const auto budget = std::chrono::milliseconds(static_cast<std::int64_t>(60 - use->refreshSeconds()) * 1000 + Announcements::pressCheckMs);
        std::unique_lock<std::mutex> lock(state_->mutex);
        state_->decided.wait_for(lock, budget, [&] { return !live(entry) || entry->checked || entry->uncertain; });
        if (!live(entry) || !entry->checked) return std::nullopt;
    }
    if (!button(id)) return std::nullopt;
    std::tuple<std::string, std::string, std::string> asked;
    int request = 0;
    {
        std::lock_guard<std::mutex> lock(state_->mutex);
        if (!live(entry)) return std::nullopt;
        asked = std::make_tuple(id, entry->item.ticket, state_->surface);
        request = ++state_->requests;
    }
    std::optional<AnnouncementCheck> answer;
    const auto state = state_;
    try
    {
        use->checkTickets(state->subject, {asked}, Announcements::pressCheckMs, [&](const std::vector<AnnouncementCheck>& results) {
            for (const auto& r : results)
            {
                if (r.id != id) continue;
                answer = r;
                applyCheck(state, r, request, use->monotonicMs());
            }
        });
    }
    catch (const Error&)
    {
        // unanswered: below
    }
    if (!answer)
    {
        // No answer in time: the announcement is uncertain, its button off, until a round confirms it.
        std::function<void()> told;
        {
            std::lock_guard<std::mutex> lock(state_->mutex);
            if (live(entry) && entry->applied < request && !entry->uncertain)
            {
                entry->uncertain = true;
                state_->decided.notify_all();
                told = state_->changed;
            }
        }
        if (told) detail::quietly(told);
        return std::nullopt;
    }
    if (use->subjectNow() != state_->subject || answer->state != "visible" || !answer->item) return std::nullopt;
    std::optional<AnnouncementButton> pressed;
    std::vector<std::string> seen;
    {
        // The action is taken and the screen closed in one step, before anything else runs: no second press gets one.
        std::lock_guard<std::mutex> lock(state_->mutex);
        if (!state_->open || state_->acted || state_->shown != id) return std::nullopt;
        // The action comes from the entry as the screen holds it now: a newer check that took the button off, changed its target or
        // made the announcement uncertain has already been applied, and this older answer must not open what it said.
        State::Entry* current = nullptr;
        for (auto& e : state_->entries)
        {
            if (e.item.id == id) current = &e;
        }
        if (current == nullptr || current->uncertain || !current->checked || current->applied < request) return std::nullopt;
        pressed = Announcements::buttonAt(current->item, use->serverNowMs());
        if (!pressed) return std::nullopt;
        state_->acted = true;
        state_->open = false;
        state_->decided.notify_all();
        for (const auto& e : state_->entries) seen.push_back(e.item.id);
    }
    use->screenClosed(state_.get());
    detail::quietly([&] { use->click(id, state_->surface); });
    if (state_->surface == "popup") detail::quietly([&] { use->close(seen, "popup"); });
    if (use->subjectNow() != state_->subject) return std::nullopt;
    return AnnouncementAction{id, pressed->kind, pressed->target};
}

void AnnouncementScreen::close()
{
    std::vector<std::string> seen;
    {
        std::lock_guard<std::mutex> lock(state_->mutex);
        if (!state_->open) return;
        state_->open = false;
        state_->decided.notify_all();
        for (const auto& e : state_->entries) seen.push_back(e.item.id);
    }
    AnnouncementsUse use(state_->life);
    if (!use) return;
    use->screenClosed(state_.get());
    if (state_->surface == "popup") detail::quietly([&] { use->close(seen, "popup"); });
}

void AnnouncementScreen::round()
{
    AnnouncementsUse use(state_->life);
    if (!use) return;
    const auto started = use->monotonicMs();
    const int refresh = use->refreshSeconds();
    std::vector<std::tuple<std::string, std::string, std::string>> order;
    int request = 0;
    {
        std::lock_guard<std::mutex> lock(state_->mutex);
        state_->roundQueued = false;
        // The next round counts from this one's start.
        state_->nextRoundAt = started + static_cast<std::int64_t>(refresh) * 1000;
        if (!state_->open) return;
        request = ++state_->requests;
        std::vector<const State::Entry*> sorted;
        for (const auto& e : state_->entries) sorted.push_back(&e);
        std::stable_sort(sorted.begin(), sorted.end(), [](const State::Entry* a, const State::Entry* b) { return a->uncertain && !b->uncertain; });
        for (const auto* e : sorted) order.emplace_back(e->item.id, e->item.ticket, state_->surface);
    }
    if (use->moduleOff()) return;
    std::set<std::string> answered;
    const auto state = state_;
    try
    {
        use->checkTickets(state->subject, order, static_cast<std::int64_t>(60 - refresh) * 1000, [&](const std::vector<AnnouncementCheck>& results) {
            for (const auto& r : results)
            {
                answered.insert(r.id);
                applyCheck(state, r, request, use->monotonicMs());
            }
        });
    }
    catch (const Error&)
    {
        // unanswered: below
    }
    std::function<void()> told;
    {
        std::lock_guard<std::mutex> lock(state_->mutex);
        for (auto& e : state_->entries)
        {
            if (answered.count(e.item.id) == 0 && e.applied < request && !e.uncertain)
            {
                e.uncertain = true;
                state_->decided.notify_all();
                told = state_->changed;
            }
        }
    }
    if (told) detail::quietly(told);
}

// ── JSON for the engine's generic calls ─────────────────────────────────

Json toJson(const AnnouncementItem& item)
{
    Json out = Json::object({{"id", item.id}, {"title", item.title}, {"body", item.body}, {"locale", item.locale}, {"image", nullptr}, {"button", nullptr},
        {"priority", item.priority}, {"startsAt", item.startsAt}, {"endsAt", item.endsAt}, {"inboxUntil", item.inboxUntil},
        {"buttonUntil", detail::orNull(item.buttonUntil)}, {"repeatHours", item.repeatHours}, {"ticket", item.ticket}, {"read", item.read},
        {"closed", item.closed}, {"popupEnded", item.popupEnded}});
    if (item.image) out["image"] = Json::object({{"url", item.image->url}, {"width", item.image->width}, {"height", item.image->height}});
    if (item.button) out["button"] = Json::object({{"label", item.button->label}, {"kind", item.button->kind}, {"target", item.button->target}});
    return out;
}

Json toJson(const AnnouncementPopup& popup)
{
    Json pages = Json::array();
    for (const auto& page : popup.pages) pages.push(toJson(page));
    return Json::object({{"pages", pages}, {"more", popup.more}, {"unreadCount", popup.unreadCount}});
}

Json toJson(const AnnouncementInbox& inbox)
{
    Json items = Json::array();
    for (const auto& item : inbox.items) items.push(toJson(item));
    return Json::object({{"items", items}, {"unreadCount", inbox.unreadCount}, {"stale", inbox.stale}});
}

Json toJson(const AnnouncementCheck& check)
{
    return Json::object({{"id", check.id}, {"surface", check.surface}, {"state", check.state}, {"item", check.item ? toJson(*check.item) : Json()}});
}
}  // namespace krtu
