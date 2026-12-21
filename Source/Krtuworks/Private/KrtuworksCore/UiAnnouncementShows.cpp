#include "UiAnnouncementShows.h"

namespace krtu::detail
{
std::optional<AnnouncementAction> UiAnnouncementShows::window()
{
    Client& client = context_.client();
    if (!context_.host().drawsAnnouncements() || !client.player()) return std::nullopt;
    AnnouncementPopup popup;
    try
    {
        popup = client.announcementsPopup();
    }
    catch (const Error&)
    {
        return std::nullopt;
    }
    if (popup.pages.empty()) return std::nullopt;
    return context_.host().announcements(client.openAnnouncementWindow(popup.pages, false));
}

std::optional<AnnouncementAction> UiAnnouncementShows::inbox()
{
    Client& client = context_.client();
    if (!context_.host().drawsAnnouncements() || !client.player()) return std::nullopt;
    AnnouncementInbox inbox;
    try
    {
        inbox = client.announcementsInbox();
    }
    catch (const Error&)
    {
        return std::nullopt;
    }
    return context_.host().announcementInbox(client.openAnnouncementInbox(inbox.items, inbox.stale), inbox.stale);
}
}  // namespace krtu::detail
