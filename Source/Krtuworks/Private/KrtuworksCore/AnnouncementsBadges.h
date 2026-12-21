#pragma once

#include <functional>
#include <map>
#include <mutex>
#include <optional>
#include <string>

namespace krtu::detail
{
/// The unread count of each player's "Announcements" section and the handler the app gave to hear it. `mutex_`
/// guards the counts and the last value told, `handlerMutex_` the handler; both are leaves.
class AnnouncementsBadges
{
public:
    AnnouncementsBadges(std::function<std::optional<std::string>()> subject, std::function<bool()> moduleOff)
        : subject_(std::move(subject)), moduleOff_(std::move(moduleOff))
    {
    }

    /// Whoever plays: 0 while the module is off or nobody plays.
    int count();
    bool knows(const std::string& owner);
    /// The count of a player not known yet.
    void seed(const std::string& owner, int value);
    void set(const std::string& owner, int value);
    /// A count that can only go down: the lower of `value` and what is kept.
    void lowerTo(const std::string& owner, int value);
    void zeroAll();
    void remove(const std::string& owner);
    void setChangedHandler(std::function<void(int)> handler);
    /// Tells the handler the count when it is not the last one told.
    void tell();

private:
    std::function<std::optional<std::string>()> subject_;
    std::function<bool()> moduleOff_;
    std::mutex mutex_;
    std::map<std::string, int> unread_;
    std::optional<int> lastTold_;
    std::mutex handlerMutex_;
    std::function<void(int)> changed_;
};
}  // namespace krtu::detail
