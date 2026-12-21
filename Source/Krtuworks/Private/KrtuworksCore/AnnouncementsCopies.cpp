#include "AnnouncementsCopies.h"

#include <algorithm>

#include "AnnouncementsParse.h"

namespace krtu::detail
{
namespace
{
Json emptyCopy()
{
    return Json::object({{"popup", nullptr}, {"inbox", nullptr}, {"unreadCount", 0}, {"nextChangeAt", nullptr}, {"offered", Json::object()}});
}
}  // namespace

std::string AnnouncementsCopies::key(const std::string& owner) const
{
    return "krtu:" + clientId_ + ":announcements:" + owner;
}

std::string AnnouncementsCopies::sharedKey() const
{
    return "krtu:" + clientId_ + ":announcements-settings";
}

Json AnnouncementsCopies::load(const std::string& owner)
{
    auto kept = getJson(store_, key(owner));
    if (!kept || !kept->isObject()) return emptyCopy();
    if (!(*kept)["offered"].isObject()) (*kept)["offered"] = Json::object();
    return *kept;
}

void AnnouncementsCopies::edit(const std::string& owner, const std::function<void(Json&)>& change)
{
    const auto lock = NamedLocks::take(key(owner) + ":lock", store_);
    auto copy = load(owner);
    change(copy);
    putJson(store_, key(owner), copy);
}

std::int64_t AnnouncementsCopies::nextSeq(const std::string& owner)
{
    std::int64_t next = 0;
    edit(owner, [&](Json& copy) {
        next = copy.getInt("seq").value_or(0) + 1;
        copy["seq"] = next;
    });
    return next;
}

void AnnouncementsCopies::mergeRecord(const std::string& from, const std::string& to)
{
    // This device's record is the device's: the merged account's entries hold pages back for the player too.
    const auto old = getJson(store_, key(from));
    if (!old || !old->isObject()) return;
    edit(to, [&](Json& copy) {
        if (!(*old)["offered"].isObject()) return;
        for (const auto& e : (*old)["offered"].members())
        {
            if (!e.second.isNumber()) continue;
            const auto here = copy["offered"].getInt(e.first).value_or(0);
            copy["offered"][e.first] = (std::max)(here, e.second.asInt());
        }
    });
    store_.remove(key(from));
}

void AnnouncementsCopies::remove(const std::string& owner)
{
    store_.remove(key(owner));
}

void AnnouncementsCopies::loadShared()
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
    openRefreshSeconds_ = ann::intOf(*kept, "openRefreshSeconds", 50);
    offlineDays_ = ann::intOf(*kept, "offlineDays", 7);
    settingsVersion_ = kept->getInt("settingsVersion").value_or(0);
    eventsMax_ = ann::intOf(*kept, "eventsMax", 30);
    recentMax_ = ann::intOf(*kept, "recentMax", 1000);
}

void AnnouncementsCopies::takeSettings(const Json& json)
{
    loadShared();
    const auto version = json["settingsVersion"].isInteger() ? json.getInt("settingsVersion") : std::nullopt;
    const int events = ann::intOf(json, "eventsMax", 0);
    const int recent = ann::intOf(json, "recentMax", 0);
    {
        std::lock_guard<std::mutex> lock(mutex_);
        const bool news = (version && *version > settingsVersion_) || (events >= 1 && events != eventsMax_) || (recent >= 1 && recent != recentMax_);
        if (!news) return;
    }
    saveShared([&](Json& stored) {
        if (version && *version > stored.getInt("settingsVersion").value_or(0))
        {
            stored["settingsVersion"] = *version;
            stored["openRefreshSeconds"] = (std::min)(50, (std::max)(10, ann::intOf(json, "openRefreshSeconds", 50)));
            stored["offlineDays"] = (std::max)(1, ann::intOf(json, "offlineDays", 7));
        }
        if (events >= 1) stored["eventsMax"] = events;
        if (recent >= 1) stored["recentMax"] = recent;
    });
}

void AnnouncementsCopies::saveShared(const std::function<void(Json&)>& change)
{
    const auto lock = NamedLocks::take(sharedKey() + ":lock", store_);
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
    openRefreshSeconds_ = ann::intOf(stored, "openRefreshSeconds", 50);
    offlineDays_ = ann::intOf(stored, "offlineDays", 7);
    eventsMax_ = ann::intOf(stored, "eventsMax", 30);
    recentMax_ = ann::intOf(stored, "recentMax", 1000);
}

AnnouncementSettings AnnouncementsCopies::settings()
{
    loadShared();
    std::lock_guard<std::mutex> lock(mutex_);
    return AnnouncementSettings{openRefreshSeconds_, offlineDays_, settingsVersion_};
}

int AnnouncementsCopies::refreshSeconds()
{
    std::lock_guard<std::mutex> lock(mutex_);
    return openRefreshSeconds_;
}

int AnnouncementsCopies::offlineDays()
{
    std::lock_guard<std::mutex> lock(mutex_);
    return offlineDays_;
}

int AnnouncementsCopies::eventsMax()
{
    std::lock_guard<std::mutex> lock(mutex_);
    return eventsMax_;
}

int AnnouncementsCopies::recentMax()
{
    std::lock_guard<std::mutex> lock(mutex_);
    return recentMax_;
}
}  // namespace krtu::detail
