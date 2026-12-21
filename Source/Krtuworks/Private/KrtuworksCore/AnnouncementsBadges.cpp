#include "AnnouncementsBadges.h"

#include <algorithm>

#include "Infrastructure.h"

namespace krtu::detail
{
int AnnouncementsBadges::count()
{
    const auto owner = subject_();
    if (!owner || moduleOff_()) return 0;
    std::lock_guard<std::mutex> lock(mutex_);
    const auto found = unread_.find(*owner);
    return found == unread_.end() ? 0 : found->second;
}

bool AnnouncementsBadges::knows(const std::string& owner)
{
    std::lock_guard<std::mutex> lock(mutex_);
    return unread_.count(owner) > 0;
}

void AnnouncementsBadges::seed(const std::string& owner, int value)
{
    std::lock_guard<std::mutex> lock(mutex_);
    if (unread_.count(owner) == 0) unread_[owner] = value;
}

void AnnouncementsBadges::set(const std::string& owner, int value)
{
    {
        std::lock_guard<std::mutex> lock(mutex_);
        unread_[owner] = (std::max)(0, value);
    }
    if (subject_() == owner) tell();
}

void AnnouncementsBadges::lowerTo(const std::string& owner, int value)
{
    int current = value;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        const auto found = unread_.find(owner);
        if (found != unread_.end()) current = found->second;
    }
    set(owner, (std::min)(value, current));
}

void AnnouncementsBadges::zeroAll()
{
    std::lock_guard<std::mutex> lock(mutex_);
    for (auto& badge : unread_) badge.second = 0;
}

void AnnouncementsBadges::remove(const std::string& owner)
{
    std::lock_guard<std::mutex> lock(mutex_);
    unread_.erase(owner);
}

void AnnouncementsBadges::setChangedHandler(std::function<void(int)> handler)
{
    std::lock_guard<std::mutex> lock(handlerMutex_);
    changed_ = std::move(handler);
}

void AnnouncementsBadges::tell()
{
    const int value = count();
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (lastTold_ == value) return;
        lastTold_ = value;
    }
    std::function<void(int)> handler;
    {
        std::lock_guard<std::mutex> lock(handlerMutex_);
        handler = changed_;
    }
    if (handler) quietly([&handler, value] { handler(value); });
}
}  // namespace krtu::detail
