#pragma once

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <functional>
#include <future>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "Api.h"

namespace krtu::detail
{
class Announcements;

/// Whether the announcements still run, shared with every screen handle: a handle that outlives the SDK does nothing,
/// and the SDK's stop waits for the screen calls already inside.
struct AnnouncementsLife
{
    std::mutex mutex;
    std::condition_variable idle;
    bool alive = true;
    int calls = 0;
    Announcements* owner = nullptr;
};

/// One call of a screen into the announcements: empty (false) once they stopped.
class AnnouncementsUse
{
public:
    explicit AnnouncementsUse(const std::shared_ptr<AnnouncementsLife>& life);
    ~AnnouncementsUse();
    AnnouncementsUse(const AnnouncementsUse&) = delete;
    AnnouncementsUse& operator=(const AnnouncementsUse&) = delete;
    explicit operator bool() const noexcept { return owner_ != nullptr; }
    Announcements* operator->() const noexcept { return owner_; }

private:
    std::shared_ptr<AnnouncementsLife> life_;
    Announcements* owner_ = nullptr;
};

/// The app's announcements, the rules of krtuworks-sdk-js/src/announcements.ts: the window's pages at a cold launch,
/// the "Announcements" section, the unread badge, the open screen's checks and what the player did with them (an event
/// queue kept on the device). Every call is synchronous; the launch read and the screens' rounds run on a worker of
/// their own, so nothing waits for them.
class Announcements
{
public:
    struct Deps
    {
        std::function<std::optional<std::string>()> subject;
        /// The id of this launch's session (made before the session opens), or nothing without sessions.
        std::function<std::optional<std::string>()> session;
        /// A gate screen is up (update required, maintenance, the build switched off, a first launch offline): no window.
        std::function<bool()> gateClosed;
        /// The announcements module as the kept config says (the last config this device read).
        std::function<bool()> moduleInConfig;
        /// The player's statistics choice as this device knows it, and its version.
        std::function<std::pair<bool, std::optional<std::int64_t>>()> consent;
        /// Asks for a send soon (the client's own flush).
        std::function<void()> sendSoon;
        std::function<void(const std::string&)> log;
    };

    static constexpr std::int64_t launchReadMs = 3000;
    static constexpr std::int64_t pressCheckMs = 2000;
    static constexpr std::int64_t deferredWaitMs = 10LL * 60LL * 1000LL;
    /// An announcement on an open screen not confirmed this long loses its button, whatever the network does.
    static constexpr std::int64_t confirmedForMs = 60000;
    static constexpr std::size_t queueMax = 100;

    Announcements(const Resolved& opts, Api& api, KeyValueStore& store, Clock& clock, Deps deps);
    ~Announcements();
    Announcements(const Announcements&) = delete;
    Announcements& operator=(const Announcements&) = delete;

    /// A player plays: the badge from the copy kept for them, and at the launch's first player the launch read (on the
    /// announcements' worker: nothing waits for it).
    void arrive(const std::string& owner);
    /// Another player plays, or nobody: the open window and screens are theirs no more.
    void playerChanged();
    /// A config read named the module's state.
    void configRead(bool on);

    AnnouncementPopup popup();
    AnnouncementInbox inbox();
    std::vector<AnnouncementCheck> check(const std::vector<std::pair<std::string, std::string>>& items, std::optional<std::int64_t> timeoutMs);
    /// `check` for items with their tickets: the pieces' results go to `take` as they come; what was not answered within
    /// `budgetMs` (checked between pieces; a piece answered past it is not taken) is left out.
    std::vector<AnnouncementCheck> checkTickets(const std::string& owner, const std::vector<std::tuple<std::string, std::string, std::string>>& items,
        std::optional<std::int64_t> budgetMs, const std::function<void(const std::vector<AnnouncementCheck>&)>& take);

    void markOffered(const std::vector<std::string>& ids);
    void markSeen(const std::string& id, const std::string& surface);
    void click(const std::string& id, const std::string& surface);
    void close(const std::vector<std::string>& ids, const std::string& surface);

    AnnouncementScreen openWindow(const std::vector<AnnouncementItem>& pages, bool markFirstSeen = true);
    AnnouncementScreen openInbox(const std::vector<AnnouncementItem>& items, bool stale);

    int unreadCount();
    void setChangedHandler(std::function<void(int)> handler);
    AnnouncementSettings settings();
    AnnouncementsFlushResult flush();
    int waiting();
    /// A deferred event or the rate limit's wait is over: the client's tick sends now.
    bool due();
    /// The client's tick: the open screens' rounds that are due go to the worker.
    void tick();
    /// The app came back to the foreground: an open "Announcements" section reads again.
    void foreground();
    void move(const std::string& from, const std::string& to);
    void drop(const std::string& owner);
    /// Stops: no screen call reaches the announcements after it, the worker ends.
    void stop();

    // For the screens.
    bool moduleOff();
    int refreshSeconds();
    std::int64_t serverNowMs() const;
    std::optional<std::string> subjectNow() const;
    std::int64_t monotonicMs() const;
    void post(std::function<void()> work);
    void screenClosed(const AnnouncementScreen::State* state);

    /// The queue entry the queue may lose when it is full: the oldest `offered`, else the oldest popup `seen` of an
    /// announcement with no close or click waiting. Nothing: none (a close or a click is never dropped for room).
    static std::optional<std::size_t> droppable(const std::vector<Json>& entries);
    static std::optional<AnnouncementItem> itemOf(const Json& raw);
    static std::optional<AnnouncementButton> buttonAt(const AnnouncementItem& item, std::int64_t nowMs);

private:
    struct ModuleTicket
    {
        int generation = 0;
        bool verified = false;
    };
    struct View
    {
        std::string impressionId;
        std::int64_t seenAt = 0;
    };

    std::string copyKey(const std::string& owner) const;
    std::string queuePrefix(const std::string& owner) const;
    std::string sharedKey() const;
    std::int64_t nowSeconds() const;
    std::int64_t wall() const;
    Json loadCopy(const std::string& owner);
    void editCopy(const std::string& owner, const std::function<void(Json&)>& edit);
    void loadShared();
    void takeSettings(const Json& json);
    /// One change of the shared settings at a time: the stored record is read again under the lock and changed there.
    void saveShared(const std::function<void(Json&)>& change);
    /// The next request number of `owner`'s reads on this device: an answer replaces a part of the copy only when its
    /// number is above the one that part last took.
    std::int64_t nextSeq(const std::string& owner);
    void remember(const std::string& owner, const std::vector<AnnouncementItem>& items);
    std::optional<std::string> ticketOf(const std::string& owner, const std::string& id);
    ModuleTicket ticketNow();
    bool applies(const ModuleTicket& ticket, bool sawOn);
    void markOffByRead();
    void tellUnread();
    void setUnread(const std::string& owner, int value);
    std::optional<std::string> localeNow() const;
    std::optional<AnnouncementPopup> readPopup(const std::string& owner);
    AnnouncementInbox inboxView(const std::string& owner, const Json& copy, bool stale);
    void beginWindow(const std::string& owner, const std::vector<std::string>& ids);
    std::optional<View> viewOf(const std::string& owner, const std::string& id, const std::string& surface);
    void readHere(const std::string& owner, const std::vector<std::string>& ids);
    std::vector<Json> entries(const std::string& owner);
    void queue(const std::string& owner, const std::string& id, const std::string& type, const std::string& surface, const std::string& impressionId,
        std::int64_t at, std::optional<std::int64_t> seenAt);
    AnnouncementsFlushResult sendFor(const std::string& owner);
    std::vector<std::shared_ptr<AnnouncementScreen::State>> screensNow();
    AnnouncementScreen openScreen(const std::string& surface, const std::vector<AnnouncementItem>& items, bool stale);

    const Resolved& opts_;
    Api& api_;
    KeyValueStore& store_;
    Clock& clock_;
    Deps deps_;
    std::shared_ptr<AnnouncementsLife> life_;
    SingleFlight<AnnouncementsFlushResult> flushing_;
    std::mutex mutex_;
    bool sharedLoaded_ = false;
    int openRefreshSeconds_ = 50;
    int offlineDays_ = 7;
    std::int64_t settingsVersion_ = 0;
    int eventsMax_ = 30;
    int recentMax_ = 1000;
    std::map<std::string, int> unread_;
    std::map<std::string, std::map<std::string, std::string>> tickets_;
    std::map<std::string, std::set<std::string>> launchOffered_;
    std::optional<std::pair<std::string, std::map<std::string, View>>> window_;
    std::map<std::string, std::pair<std::string, View>> inboxViews_;
    std::vector<std::weak_ptr<AnnouncementScreen::State>> screens_;
    // The launch read.
    bool launchDone_ = false;
    std::optional<std::string> launchOwner_;
    std::int64_t launchSentAt_ = 0;
    std::shared_ptr<std::atomic<std::int64_t>> launchArrivedAt_;
    std::shared_future<std::optional<AnnouncementPopup>> launchAnswer_;
    bool launchUsed_ = false;
    // The module's state in this run: the kept config only says what an offline launch shows.
    bool moduleVerified_ = false;
    bool moduleOnByConfig_ = true;
    bool offByRead_ = false;
    int moduleGeneration_ = 0;
    std::int64_t backoffUntil_ = 0;
    std::int64_t lastMade_ = 0;
    std::optional<std::int64_t> wakeAt_;
    std::size_t maxItems_ = static_cast<std::size_t>(-1);
    std::optional<int> lastTold_;
    std::mutex handlerMutex_;
    std::function<void(int)> changed_;
    std::atomic<bool> stopped_{false};
    Worker worker_;
};
}  // namespace krtu::detail
