// The client's calls about announcements. Each forwards to the part (see Client.cpp).
#include "ClientImpl.h"

namespace krtu
{
AnnouncementPopup Client::announcementsPopup()
{
    return impl_->s.announcements.popup();
}

AnnouncementInbox Client::announcementsInbox()
{
    return impl_->s.announcements.inbox();
}

int Client::announcementsUnread()
{
    return impl_->s.announcements.unreadCount();
}

void Client::setAnnouncementsChangedHandler(std::function<void(int)> handler)
{
    impl_->s.announcements.setChangedHandler(std::move(handler));
}

AnnouncementSettings Client::announcementSettings()
{
    return impl_->s.announcements.settings();
}

std::vector<AnnouncementCheck> Client::announcementsCheck(const std::vector<std::pair<std::string, std::string>>& items, std::optional<std::int64_t> timeoutMs)
{
    return impl_->s.announcements.check(items, timeoutMs);
}

void Client::announcementsMarkOffered(const std::vector<std::string>& ids)
{
    impl_->s.announcements.markOffered(ids);
}

void Client::announcementsMarkSeen(const std::string& id, const std::string& surface)
{
    impl_->s.announcements.markSeen(id, surface);
}

void Client::announcementsClick(const std::string& id, const std::string& surface)
{
    impl_->s.announcements.click(id, surface);
}

void Client::announcementsClose(const std::vector<std::string>& ids, const std::string& surface)
{
    impl_->s.announcements.close(ids, surface);
}

AnnouncementScreen Client::openAnnouncementWindow(const std::vector<AnnouncementItem>& pages, bool markFirstSeen)
{
    return impl_->s.announcements.openWindow(pages, markFirstSeen);
}

AnnouncementScreen Client::openAnnouncementInbox(const std::vector<AnnouncementItem>& items, bool stale)
{
    return impl_->s.announcements.openInbox(items, stale);
}

AnnouncementsFlushResult Client::flushAnnouncements()
{
    return impl_->s.announcements.flush();
}
}  // namespace krtu
