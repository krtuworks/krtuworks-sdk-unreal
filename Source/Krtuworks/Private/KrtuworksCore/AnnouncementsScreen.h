#pragma once

#include <condition_variable>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <vector>

#include "AnnouncementsLife.h"
#include "KrtuworksCore/AnnouncementsTypes.h"

namespace krtu
{
/// A screen's state: what it shows, which request each announcement last took, whether it is open.
struct AnnouncementScreen::State
{
    struct Entry
    {
        AnnouncementItem item;
        bool uncertain = false;
        int applied = 0;
        /// When the server last confirmed it (the SDK's monotonic clock).
        std::int64_t confirmedAt = 0;
        /// The server confirmed it on this screen at least once: a press before that waits for the screen's first check.
        bool checked = false;
    };

    std::shared_ptr<detail::AnnouncementsLife> life;
    std::string subject;
    std::string surface;
    mutable std::mutex mutex;
    /// Woken when a check decides an announcement (confirmed, uncertain or gone) or the screen stops being open.
    std::condition_variable decided;
    std::vector<Entry> entries;
    int requests = 0;
    bool open = true;
    std::optional<std::string> shown;
    std::function<void()> changed;
    std::int64_t nextRoundAt = 0;
    bool roundQueued = false;
    /// A press already gave its action: a screen gives at most one.
    bool acted = false;
    /// A sample screen over fixed announcements: no SDK behind it, nothing is asked or sent.
    bool sample = false;
    /// The screen shows an offline copy (a section opened without an answer): cleared by the first successful read.
    bool fromCopy = false;
};
}  // namespace krtu
