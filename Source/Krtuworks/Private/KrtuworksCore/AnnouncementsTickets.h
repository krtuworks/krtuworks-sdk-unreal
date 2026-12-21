#pragma once

#include <map>
#include <mutex>
#include <optional>
#include <string>
#include <vector>

#include "AnnouncementsCopies.h"

namespace krtu::detail
{
/// The ticket the server gave each announcement this run has seen, per player; the kept copy answers for the rest. Its
/// mutex is a leaf.
class AnnouncementsTickets
{
public:
    explicit AnnouncementsTickets(AnnouncementsCopies& copies) : copies_(copies) {}

    void remember(const std::string& owner, const std::vector<AnnouncementItem>& items);
    std::optional<std::string> ticketOf(const std::string& owner, const std::string& id);

private:
    AnnouncementsCopies& copies_;
    std::mutex mutex_;
    std::map<std::string, std::map<std::string, std::string>> tickets_;
};
}  // namespace krtu::detail
