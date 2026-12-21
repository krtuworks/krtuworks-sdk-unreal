#pragma once

#include <chrono>
#include <cstdint>
#include <optional>
#include <string>

#include "Identity.h"

namespace krtu::detail
{
/// Who plays as the calls of this thread see it, and how long this client has run. No lock of its own (the identity's
/// state mutex answers who plays).
class ClientContext
{
public:
    ClientContext(Identity& identity, Clock& clock);

    /// The player of the moment this thread's calls are bound to (Client::atMoment), else the one who plays now.
    std::optional<std::string> subject() const;
    /// The moment a call made now belongs to: the player, the time, the device's clock.
    CallMoment moment() const;
    /// Milliseconds since this client was made.
    std::int64_t uptimeMs() const;

private:
    Identity& identity_;
    Clock& clock_;
    std::chrono::steady_clock::time_point started_;
};
}  // namespace krtu::detail
