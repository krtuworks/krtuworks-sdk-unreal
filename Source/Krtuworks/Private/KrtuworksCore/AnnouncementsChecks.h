#pragma once

#include <cstdint>
#include <functional>
#include <mutex>
#include <optional>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include "AnnouncementsCopies.h"
#include "AnnouncementsModule.h"
#include "AnnouncementsTickets.h"
#include "AnnouncementsTiming.h"
#include "AnnouncementsWire.h"
#include "Api.h"

namespace krtu::detail
{
/// Asks the server whether announcements are still what they were (visible, changed, gone), in pieces of the size the
/// server last allowed. `mutex_` guards that size and is a leaf.
class AnnouncementsChecks
{
public:
    /// How long a press waits for the answer before it opens nothing.
    static constexpr std::int64_t pressCheckMs = 2000;

    AnnouncementsChecks(Api& api, AnnouncementsCopies& copies, AnnouncementsModule& module, AnnouncementsTickets& tickets, AnnouncementsTiming& timing,
        const AnnouncementsWire& wire);

    /// Items are (id, surface); the SDK's own tickets stand for them. At most `timeoutMs` (when given) is spent.
    std::vector<AnnouncementCheck> check(const std::string& owner, const std::vector<std::pair<std::string, std::string>>& items, std::optional<std::int64_t> timeoutMs);
    /// `check` for items with their tickets: the pieces' results go to `take` as they come; what was not answered within
    /// `budgetMs` (checked between pieces; a piece answered past it is not taken) is left out.
    std::vector<AnnouncementCheck> checkTickets(const std::string& owner, const std::vector<std::tuple<std::string, std::string, std::string>>& items,
        std::optional<std::int64_t> budgetMs, const std::function<void(const std::vector<AnnouncementCheck>&)>& take);

private:
    std::size_t pieceSize(std::size_t rest);
    std::vector<AnnouncementCheck> results(const Json& json);

    Api& api_;
    AnnouncementsCopies& copies_;
    AnnouncementsModule& module_;
    AnnouncementsTickets& tickets_;
    AnnouncementsTiming& timing_;
    const AnnouncementsWire& wire_;
    std::mutex mutex_;
    std::size_t maxItems_ = static_cast<std::size_t>(-1);
};
}  // namespace krtu::detail
