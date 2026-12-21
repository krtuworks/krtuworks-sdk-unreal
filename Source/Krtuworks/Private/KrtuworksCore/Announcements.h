#pragma once

#include <atomic>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include "AnnouncementsBadges.h"
#include "OwnerData.h"
#include "AnnouncementsChecks.h"
#include "AnnouncementsCopies.h"
#include "AnnouncementsInboxReads.h"
#include "AnnouncementsLife.h"
#include "AnnouncementsMarks.h"
#include "AnnouncementsModule.h"
#include "AnnouncementsParse.h"
#include "AnnouncementsQueue.h"
#include "AnnouncementsScreen.h"
#include "AnnouncementsScreens.h"
#include "AnnouncementsSender.h"
#include "AnnouncementsTickets.h"
#include "AnnouncementsTiming.h"
#include "AnnouncementsWindow.h"
#include "AnnouncementsWire.h"
#include "Api.h"

namespace krtu::detail
{
/// The app's announcements, the rules of krtuworks-sdk-js/src/announcements.ts: the window's pages at a cold launch,
/// the "Announcements" section, the unread badge, the open screen's checks and what the player did with them (an event
/// queue kept on the device). Every call is synchronous; the launch read and the screens' rounds run on a worker of
/// their own, so nothing waits for them.
///
/// This class builds the parts, wires them and passes the calls on; each part owns its state and its mutex.
/// Mutexes (all leaves: nothing is called while one is held; the part named guards the state named):
///   AnnouncementsCopies   the shared settings
///   AnnouncementsTickets  the tickets by player and announcement
///   AnnouncementsModule   the module's state in this run
///   AnnouncementsBadges   the counts and the last value told; the handler has a mutex of its own
///   AnnouncementsScreens  the list of open screens (a screen's own mutex is taken after it is released)
///   AnnouncementsQueue    the last time stamp an entry was made at
///   AnnouncementsSender   the rate limit's wait and the next wake
///   AnnouncementsWindow   the open window, the launch's offered pages and the launch read
///   AnnouncementsInboxReads the section's views
///   AnnouncementsChecks   the item limit
/// Named locks (taken across clients on one store) nest in one order only: the queue's `send` lock, then a player's
/// copy lock or the shared settings' lock; the queue's `lock` of the two players of a move, the smaller key first,
/// holds nothing else; a copy lock is never held while another named lock is taken.
class Announcements : public OwnerData
{
public:
    /// Nothing is read for the anonymous owner: the first player's own read is the first.
    void adoptAnonymous(const std::string&) override {}
    void merged(const std::string& previous, const std::string& current) override { move(previous, current); }
    void deleted(const std::string& owner) override { drop(owner); }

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

    static constexpr std::int64_t launchReadMs = AnnouncementsWindow::launchReadMs;
    static constexpr std::int64_t pressCheckMs = AnnouncementsChecks::pressCheckMs;
    static constexpr std::int64_t deferredWaitMs = AnnouncementsSender::deferredWaitMs;
    /// An announcement on an open screen not confirmed this long loses its button, whatever the network does.
    static constexpr std::int64_t confirmedForMs = 60000;
    static constexpr std::size_t queueMax = AnnouncementsQueue::capacity;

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

    static std::optional<std::size_t> droppable(const std::vector<Json>& entries) { return AnnouncementsQueue::droppable(entries); }
    static std::optional<AnnouncementItem> itemOf(const Json& raw) { return ann::itemOf(raw); }
    static std::optional<AnnouncementButton> buttonAt(const AnnouncementItem& item, std::int64_t nowMs) { return ann::buttonAt(item, nowMs); }

private:
    /// The module's read said it is off: badges, screens and the app are told.
    void readWentOff();

    const Resolved& opts_;
    Deps deps_;
    std::shared_ptr<AnnouncementsLife> life_;
    std::atomic<bool> stopped_{false};
    AnnouncementsTiming timing_;
    AnnouncementsWire wire_;
    AnnouncementsCopies copies_;
    AnnouncementsTickets tickets_;
    AnnouncementsModule module_;
    AnnouncementsBadges badges_;
    AnnouncementsScreens screens_;
    AnnouncementsQueue queue_;
    AnnouncementsWindow window_;
    AnnouncementsInboxReads inboxReads_;
    AnnouncementsChecks checks_;
    AnnouncementsSender sender_;
    AnnouncementsMarks marks_;
    Worker worker_;
};
}  // namespace krtu::detail
