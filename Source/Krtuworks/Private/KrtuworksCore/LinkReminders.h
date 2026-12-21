#pragma once

#include <cstdint>
#include <mutex>
#include <string>

#include "ClientHandlers.h"
#include "Identity.h"
#include "RemoteConfig.h"
#include "Sessions.h"

namespace krtu::detail
{
/// "Link a Krtuworks ID" for guests: when the app's reminder rules say a guest should hear it (a first achievement, a
/// first save, enough play time) the game's handler is told, at most once per quiet window. `mutex_` guards
/// `countedActive_` (the seconds already counted into the stored play time) and is held while the session's active
/// seconds are read (the session keeper's mutex, a leaf).
class LinkReminders
{
public:
    LinkReminders(const Resolved& opts, KeyValueStore& store, Identity& identity, RemoteConfig& config, SessionKeeper& sessions, ClientHandlers& handlers);

    /// `reason` is `first_achievement`, `first_save` or `play_time`.
    void remind(const std::string& reason);

private:
    const Resolved& opts_;
    KeyValueStore& store_;
    Identity& identity_;
    RemoteConfig& config_;
    SessionKeeper& sessions_;
    ClientHandlers& handlers_;
    std::mutex mutex_;
    std::int64_t countedActive_ = 0;
};
}  // namespace krtu::detail
