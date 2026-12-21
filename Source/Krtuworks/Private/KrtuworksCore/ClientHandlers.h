#pragma once

#include <functional>
#include <mutex>
#include <string>
#include <utility>

#include "Infrastructure.h"

namespace krtu::detail
{
/// One handler the app set (or none): set under its own mutex, read as one copy, never called under it.
template <class Fn>
class HandlerSlot
{
public:
    void set(Fn handler)
    {
        std::lock_guard<std::mutex> lock(mutex_);
        fn_ = std::move(handler);
    }

    Fn get() const
    {
        std::lock_guard<std::mutex> lock(mutex_);
        return fn_;
    }

private:
    mutable std::mutex mutex_;
    Fn fn_;
};

/// What the client tells its app: each slot is one handler of the client's public API (the handler is the app's, so
/// one that throws is its own problem). Every slot's mutex is a leaf: a handler is read as a copy and called after it
/// is released.
class ClientHandlers
{
public:
    explicit ClientHandlers(Clock& clock);

    HandlerSlot<std::function<void(const IdentityChange&)>> identityChanged;
    HandlerSlot<std::function<void(const EconomyInventory&)>> economyChanged;
    HandlerSlot<std::function<void(const MergeSettlement&)>> mergeSettled;
    HandlerSlot<std::function<void(const std::string&)>> linkReminder;
    HandlerSlot<std::function<bool(const BugReportView&)>> bugFixed;
    HandlerSlot<std::function<bool(const CrashIssueView&)>> crashFixed;
    HandlerSlot<std::function<void(const CrashedLastTime&)>> crashedLate;
    HandlerSlot<std::function<void(const PlatformLink&)>> platformLinkNotice;
    HandlerSlot<std::function<void(const PlatformSaveConflict&)>> platformSaveConflict;

    /// Runs a notice handler as a call of `about` (callMoment().subject inside it): a layer that hands the notice
    /// to another thread checks the player it was decided for, not whoever plays by the time it looks.
    template <class Tell>
    auto tellAbout(const std::string& about, Tell&& tell) const
    {
        CallMoment moment;
        moment.subject = about;
        moment.createdAt = isoNow();
        moment.monotonicMs = clock_.monotonicMs();
        const MomentScope scope(moment);
        return tell();
    }

    /// The handler hears `change`, its failure swallowed.
    void tellIdentityChanged(const IdentityChange& change) const;
    /// Whether the app's handler took the news of a fixed report (no handler: it did not, and the news waits).
    bool tellBugFixed(const std::string& who, const BugReportView& report) const;
    bool tellCrashFixed(const std::string& who, const CrashIssueView& issue) const;
    /// The handler hears a crash found after the start as a call of the crashed launch's player, its failure swallowed.
    void tellCrashedLate(const CrashedLastTime& crash) const;
    /// The handler hears a platform cloud conflict as a call of `owner`, its failure swallowed.
    void tellPlatformSaveConflict(const std::string& owner, const PlatformSaveConflict& conflict) const;

private:
    Clock& clock_;
};
}  // namespace krtu::detail
