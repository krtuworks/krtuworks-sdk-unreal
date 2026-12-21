#pragma once

#include <cstdint>
#include <functional>
#include <optional>
#include <string>

#include "EconomyCalls.h"
#include "EconomyChanges.h"
#include "EconomyCopy.h"
#include "EconomyFillStore.h"
#include "EconomyFlights.h"

namespace krtu::detail
{
/// The reads of the economy: the inventory (kept on the device, offline the kept copy marked stale) and the catalog.
class EconomyReads
{
public:
    using SessionId = std::function<std::optional<std::string>(bool open)>;

    /// `beforeRead(owner)` runs before every inventory read: the fills that expired go, the pending ones are sent once more.
    EconomyReads(const Resolved& opts, const EconomyKeys& keys, const EconomyCalls& calls, EconomyCopy& copy, EconomyFlights& flights,
        EconomyFillStore& fills, EconomyChanges& changes, SessionId sessionId, std::function<void(const std::string& owner)> beforeRead);

    EconomyInventory inventory();
    std::optional<EconomyInventory> keptInventory();
    EconomyCatalog catalog();

private:
    EconomyInventory answered(const std::string& owner, std::int64_t seq, const Json& raw);
    /// A read answered while a write finished (or that the list cannot vouch for), or while a fill's outcome is unknown, may carry the
    /// view from before the write: it replaces nothing and clears no pending resync, which stays until a read that started after the
    /// last write, and after every unknown fill has ended, has answered. Without a copy the answer is shown but not kept. The caller
    /// holds the player's lock.
    EconomyInventory setAsideLocked(const std::string& owner, const Json& raw, std::int64_t now);

    const Resolved& opts_;
    const EconomyKeys& keys_;
    const EconomyCalls& calls_;
    EconomyCopy& copy_;
    EconomyFlights& flights_;
    EconomyFillStore& fills_;
    EconomyChanges& changes_;
    SessionId sessionId_;
    std::function<void(const std::string&)> beforeRead_;
};
}  // namespace krtu::detail
