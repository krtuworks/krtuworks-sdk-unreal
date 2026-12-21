#pragma once

#include <cstdint>
#include <functional>
#include <mutex>
#include <optional>
#include <string>
#include <utility>

#include "EconomyCalls.h"
#include "EconomyCopy.h"
#include "EconomyFillStore.h"

namespace krtu::detail
{
/// What is told to the app when the kept inventory changes: the handler it gave, and the inventory as the copy and the pending
/// fills show it. `handlerMutex_` guards the handler and is a leaf: the handler runs after it is released.
class EconomyChanges
{
public:
    using Handler = std::function<void(const std::string& owner, const EconomyInventory&)>;

    EconomyChanges(const EconomyKeys& keys, EconomyCopy& copy, EconomyFillStore& fills, const EconomyCalls& calls) : keys_(keys), copy_(copy), fills_(fills), calls_(calls) {}

    void setHandler(Handler handler);
    /// Writes what `build` makes of the kept copy, under the player's lock, when the answer of request `seq` is newer than the one the
    /// copy holds; tells the handler when it was taken and gives the inventory the copy holds afterwards and whether this answer was taken.
    std::pair<std::optional<EconomyInventory>, bool> keepIfNewer(const std::string& owner, std::int64_t seq,
        const std::function<std::optional<Json>(const std::optional<Json>&)>& build, bool carryResync = false, bool unsure = false, const std::string& ended = std::string());
    /// Tells the handler an answer that was taken and gives the inventory the copy holds (call it without the lock).
    /// `ended`: the fill whose result this answer is, still stored for a moment, is not pending any more. An answer whose balance
    /// may be the older one (`unsure`) is told as stale until the read that follows it has answered.
    std::pair<std::optional<EconomyInventory>, bool> tell(const std::string& owner, const std::pair<std::optional<Json>, bool>& outcome, bool unsure,
        const std::string& ended = std::string());
    /// Tells the handler the kept copy again, with the slots whose fill is pending as they are now.
    void announce(const std::string& owner);
    /// Writes a late fill's slot into the kept copy without touching its answer number (only while that slot is still empty at the version
    /// the fill named), and marks the copy for a new read.
    void keepFilledSlot(const std::string& owner, const Json& fill, const std::string& group, const std::string& emptyVersion);

private:
    /// The answer is the owner's: another player who signed in meanwhile hears nothing of it.
    void hear(const std::string& owner, const EconomyInventory& inventory);

    const EconomyKeys& keys_;
    EconomyCopy& copy_;
    EconomyFillStore& fills_;
    const EconomyCalls& calls_;
    std::mutex handlerMutex_;
    Handler changed_;
};
}  // namespace krtu::detail
