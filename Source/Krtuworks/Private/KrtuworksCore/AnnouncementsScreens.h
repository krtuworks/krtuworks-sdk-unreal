#pragma once

#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <vector>

#include "AnnouncementsLife.h"
#include "AnnouncementsScreen.h"
#include "AnnouncementsTiming.h"

namespace krtu::detail
{
/// The screens open now (weakly held: a screen the app let go is gone from here too) and what the announcements do to
/// them: open one, close them all, empty them when the module goes off, send them their rounds. Its mutex only guards
/// the list and is a leaf; a screen's own mutex is never taken while it is held.
class AnnouncementsScreens
{
public:
    AnnouncementsScreens(std::shared_ptr<AnnouncementsLife> life, AnnouncementsTiming& timing, std::function<std::optional<std::string>()> subject,
        std::function<void(std::function<void()>)> post);

    /// Throws `signed_out` when nobody plays.
    AnnouncementScreen open(const std::string& surface, const std::vector<AnnouncementItem>& items, bool stale);
    std::vector<std::shared_ptr<AnnouncementScreen::State>> now();
    void closed(const AnnouncementScreen::State* state);
    /// Every screen stops being open; the list stays.
    void closeAll();
    /// Every screen stops being open and the list is emptied.
    void forgetAll();
    /// The module's state changed: off empties the open screens, on makes their next round due now.
    void moduleChanged(bool on);
    /// The rounds that are due go to the worker.
    void tick();
    /// An open "Announcements" section shows `read()`'s answer in place of what it held (unless the answer is a kept copy).
    void reloadInboxes(const std::function<AnnouncementInbox()>& read);

private:
    std::shared_ptr<AnnouncementsLife> life_;
    AnnouncementsTiming& timing_;
    std::function<std::optional<std::string>()> subject_;
    std::function<void(std::function<void()>)> post_;
    std::mutex mutex_;
    std::vector<std::weak_ptr<AnnouncementScreen::State>> screens_;
};
}  // namespace krtu::detail
