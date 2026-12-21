#pragma once

#include <atomic>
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

#include "AnnouncementsBadges.h"
#include "AnnouncementsCopies.h"
#include "AnnouncementsModule.h"
#include "AnnouncementsParse.h"
#include "AnnouncementsQueue.h"
#include "AnnouncementsTickets.h"
#include "AnnouncementsTiming.h"
#include "AnnouncementsWire.h"
#include "Api.h"

namespace krtu::detail
{
/// The window of a cold launch: the read made when the launch's first player arrives (on the announcements' worker),
/// the pages it answered, what the player has looked at in the open window and which pages this launch already offered.
/// `mutex_` guards all of that and is a leaf.
class AnnouncementsWindow
{
public:
    struct Deps
    {
        std::function<std::optional<std::string>()> subject;
        /// A gate screen is up (update required, maintenance, the build switched off, a first launch offline): no window.
        std::function<bool()> gateClosed;
        std::function<bool()> stopped;
        std::function<void(std::function<void()>)> post;
        /// A player arrives (the popup asked before the client's start reached it makes the launch read this way).
        std::function<void(const std::string&)> arrive;
    };

    /// A launch read slower than this opens no window.
    static constexpr std::int64_t launchReadMs = 3000;

    AnnouncementsWindow(Api& api, AnnouncementsCopies& copies, AnnouncementsModule& module, AnnouncementsTickets& tickets, AnnouncementsBadges& badges,
        AnnouncementsQueue& queue, AnnouncementsTiming& timing, const AnnouncementsWire& wire, Deps deps);

    /// The window's pages (the launch read's answer the first time, a fresh read after), without the pages this launch
    /// already offered and the ones the player closed.
    AnnouncementPopup popup();
    /// The launch's first player arrived: the launch read goes to the worker.
    void beginLaunchRead(const std::string& owner);
    /// A window opens on `ids`: they count as offered in this launch, and nothing in it is looked at yet.
    void begin(const std::string& owner, const std::vector<std::string>& ids);
    void end();
    /// Notes that `owner` looked at `id`: false when this window had it looked at already.
    bool trySee(const std::string& owner, const std::string& id, const AnnouncementView& view);
    std::optional<AnnouncementView> viewOf(const std::string& owner, const std::string& id);

private:
    struct Kept
    {
        std::optional<Json> pages;
        bool more = false;
        int unread = 0;
        bool badge = false;
        bool newest = true;
    };
    struct Launch
    {
        std::shared_future<std::optional<AnnouncementPopup>> answer;
        std::shared_ptr<std::atomic<std::int64_t>> arrivedAt;
        std::int64_t sentAt = 0;
    };

    std::optional<AnnouncementPopup> readPopup(const std::string& owner);
    Json requestBody(const Json& copy);
    Kept keep(const std::string& owner, const Json& json, std::int64_t seq);
    AnnouncementPopup none();
    /// The launch's answer when this call may use it (the launch's player, once), else nothing.
    std::optional<Launch> takeLaunch(const std::string& owner);
    std::optional<AnnouncementPopup> answerFor(const std::string& owner);

    Api& api_;
    AnnouncementsCopies& copies_;
    AnnouncementsModule& module_;
    AnnouncementsTickets& tickets_;
    AnnouncementsBadges& badges_;
    AnnouncementsQueue& queue_;
    AnnouncementsTiming& timing_;
    const AnnouncementsWire& wire_;
    Deps deps_;
    std::mutex mutex_;
    std::map<std::string, std::set<std::string>> launchOffered_;
    std::optional<std::pair<std::string, std::map<std::string, AnnouncementView>>> window_;
    bool launchDone_ = false;
    std::optional<std::string> launchOwner_;
    std::int64_t launchSentAt_ = 0;
    std::shared_ptr<std::atomic<std::int64_t>> launchArrivedAt_;
    std::shared_future<std::optional<AnnouncementPopup>> launchAnswer_;
    bool launchUsed_ = false;
};
}  // namespace krtu::detail
