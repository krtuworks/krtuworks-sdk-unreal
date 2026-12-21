#pragma once

#include <condition_variable>
#include <memory>
#include <mutex>

namespace krtu::detail
{
class Announcements;

/// Whether the announcements still run, shared with every screen handle: a handle that outlives the SDK does nothing,
/// and the SDK's stop waits for the screen calls already inside.
struct AnnouncementsLife
{
    std::mutex mutex;
    std::condition_variable idle;
    bool alive = true;
    int calls = 0;
    Announcements* owner = nullptr;
};

/// One call of a screen into the announcements: empty (false) once they stopped.
class AnnouncementsUse
{
public:
    explicit AnnouncementsUse(const std::shared_ptr<AnnouncementsLife>& life);
    ~AnnouncementsUse();
    AnnouncementsUse(const AnnouncementsUse&) = delete;
    AnnouncementsUse& operator=(const AnnouncementsUse&) = delete;
    explicit operator bool() const noexcept { return owner_ != nullptr; }
    Announcements* operator->() const noexcept { return owner_; }

private:
    std::shared_ptr<AnnouncementsLife> life_;
    Announcements* owner_ = nullptr;
};
}  // namespace krtu::detail
