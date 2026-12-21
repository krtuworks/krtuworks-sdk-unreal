#pragma once

#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "AnnouncementsCopies.h"
#include "AnnouncementsInboxReads.h"
#include "AnnouncementsQueue.h"
#include "AnnouncementsTiming.h"
#include "AnnouncementsWindow.h"

namespace krtu::detail
{
/// What the player did with an announcement (offered, seen, clicked, closed): the views it keeps, the kept copy's
/// record and the queued events. It keeps no state of its own.
class AnnouncementsMarks
{
public:
    AnnouncementsMarks(std::function<std::optional<std::string>()> subject, AnnouncementsTiming& timing, AnnouncementsCopies& copies, AnnouncementsWindow& window,
        AnnouncementsInboxReads& inbox, AnnouncementsQueue& queue);

    void offered(const std::vector<std::string>& ids);
    void seen(const std::string& id, const std::string& surface);
    void clicked(const std::string& id, const std::string& surface);
    void closed(const std::vector<std::string>& ids, const std::string& surface);

private:
    std::optional<AnnouncementView> viewOf(const std::string& owner, const std::string& id, const std::string& surface);

    std::function<std::optional<std::string>()> subject_;
    AnnouncementsTiming& timing_;
    AnnouncementsCopies& copies_;
    AnnouncementsWindow& window_;
    AnnouncementsInboxReads& inbox_;
    AnnouncementsQueue& queue_;
};
}  // namespace krtu::detail
