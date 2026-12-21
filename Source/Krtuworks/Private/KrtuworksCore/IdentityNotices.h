#pragma once

#include <condition_variable>
#include <cstdint>
#include <deque>
#include <functional>
#include <mutex>
#include <optional>
#include <string>
#include <thread>

#include "IdentityListeners.h"
#include "Infrastructure.h"
#include "KrtuworksCore/Types.h"

namespace krtu::detail
{
class IdentityNotices;

/// An identity section: the identity lock, and a mark on the notices that one is open. Letting it go releases the lock first, then delivers what was queued meanwhile.
class IdentitySection
{
public:
    IdentitySection(IdentityNotices& owner, SharedLock inner);
    IdentitySection(IdentitySection&& other) noexcept;
    IdentitySection& operator=(IdentitySection&&) = delete;
    ~IdentitySection();

private:
    IdentityNotices* owner_;
    std::optional<SharedLock> inner_;
};

/// What the app is told of who plays, in the order the state changed and never while the identity lock is held. A notice is queued where the state
/// changes (under the lock, so the queue order is the order of the changes); one drainer delivers the queue once no identity section is open, one notice
/// at a time. A listener may call any identity API: what it causes is queued behind the notice it is handling and delivered by the drainer that is
/// already running, so the thread that told a change may return before anyone heard it. One mutex, `mutex_`, guards the queue, the flags and the
/// counts; listeners are called with it released.
class IdentityNotices
{
public:
    explicit IdentityNotices(IdentityListeners& listeners) : listeners_(listeners) {}

    /// Every listener hears the change.
    void tell(const IdentityChange& change);
    /// The deleted-account handler hears `subject`.
    void tellDeleted(const std::string& subject);
    /// Marks a section open for as long as the returned object lives.
    IdentitySection open(SharedLock inner) { return IdentitySection(*this, std::move(inner)); }
    /// Waits until every notice told before this call was delivered (at once on the thread delivering them: a listener would wait for itself).
    void waitHeard();
    /// How many notices were told so far.
    std::uint64_t toldSoFar();

private:
    friend class IdentitySection;
    void post(std::function<void()> deliver);
    void begin();
    void end();
    void drain();

    IdentityListeners& listeners_;
    std::mutex mutex_;
    std::deque<std::function<void()>> queue_;
    std::condition_variable heard_;
    int sections_ = 0;
    bool draining_ = false;
    std::thread::id drainer_;
    std::uint64_t told_ = 0;
    std::uint64_t delivered_ = 0;
};
}  // namespace krtu::detail
