#include "AnnouncementsTickets.h"

#include "AnnouncementsParse.h"

namespace krtu::detail
{
void AnnouncementsTickets::remember(const std::string& owner, const std::vector<AnnouncementItem>& items)
{
    std::lock_guard<std::mutex> lock(mutex_);
    auto& map = tickets_[owner];
    for (const auto& item : items) map[item.id] = item.ticket;
}

std::optional<std::string> AnnouncementsTickets::ticketOf(const std::string& owner, const std::string& id)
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
    const auto copy = copies_.load(owner);
    for (const auto* list : {&copy["popup"]["pages"], &copy["inbox"]["items"]})
    {
        if (!list->isArray()) continue;
        for (const auto& raw : list->items())
        {
            if (ann::text(raw, "id") == id && !ann::text(raw, "ticket").empty()) return ann::text(raw, "ticket");
        }
    }
    return std::nullopt;
}
}  // namespace krtu::detail
