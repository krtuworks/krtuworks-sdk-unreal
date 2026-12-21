#pragma once

#include <functional>
#include <map>
#include <mutex>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "AnnouncementsBadges.h"
#include "AnnouncementsCopies.h"
#include "AnnouncementsModule.h"
#include "AnnouncementsParse.h"
#include "AnnouncementsTickets.h"
#include "AnnouncementsTiming.h"
#include "AnnouncementsWire.h"
#include "Api.h"

namespace krtu::detail
{
/// The "Announcements" section: its reads (revalidated with the kept copy's etag; offline the copy itself, marked
/// stale) and what the player has looked at in it. `mutex_` guards the views and is a leaf.
class AnnouncementsInboxReads
{
public:
    struct Deps
    {
        std::function<std::optional<std::string>()> subject;
        std::function<bool()> stopped;
        /// The announcements module as the kept config says.
        std::function<bool()> moduleInConfig;
    };

    AnnouncementsInboxReads(Api& api, AnnouncementsCopies& copies, AnnouncementsModule& module, AnnouncementsTickets& tickets, AnnouncementsBadges& badges,
        AnnouncementsTiming& timing, const AnnouncementsWire& wire, Deps deps);

    AnnouncementInbox get();
    void recordView(const std::string& owner, const std::string& id, const AnnouncementView& view);
    std::optional<AnnouncementView> viewOf(const std::string& owner, const std::string& id);
    /// `ids` are read and closed here: the kept copy and the badge say so.
    void readHere(const std::string& owner, const std::vector<std::string>& ids);

private:
    AnnouncementInbox othersView();
    AnnouncementInbox view(const std::string& owner, const Json& copy, bool stale);
    AnnouncementInbox confirmed(const std::string& owner, const std::optional<std::string>& sentEtag, std::int64_t seq);
    AnnouncementInbox replaced(const std::string& owner, const Answer& answer, std::int64_t seq);

    Api& api_;
    AnnouncementsCopies& copies_;
    AnnouncementsModule& module_;
    AnnouncementsTickets& tickets_;
    AnnouncementsBadges& badges_;
    AnnouncementsTiming& timing_;
    const AnnouncementsWire& wire_;
    Deps deps_;
    std::mutex mutex_;
    std::map<std::string, std::pair<std::string, AnnouncementView>> views_;
};
}  // namespace krtu::detail
