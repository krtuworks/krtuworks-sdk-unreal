#pragma once

#include <array>
#include <condition_variable>
#include <cstdint>
#include <cstddef>
#include <exception>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <string>

#include "EconomyCalls.h"
#include "EconomyChanges.h"
#include "EconomyCopy.h"
#include "EconomyFillStore.h"
#include "EconomyFlights.h"

namespace krtu::detail
{
/// The currency fill of a slot: one fill of a slot at a time (a second ask for the same item joins the first, one for another item
/// waits for it), sent until the server's terminal answer is known and kept on the device meanwhile. `fillsMutex_` guards the
/// fills running now and is a leaf; a running fill's own mutex is taken after it is released.
class EconomySlots
{
public:
    /// The waits before each repeat of a fill whose answer was lost; one more send follows each (the fill stays pending after the last).
    static constexpr std::array<std::int64_t, 5> retryWaitsMs{250, 500, 1000, 2000, 4000};
    static constexpr std::size_t sendAttempts = retryWaitsMs.size() + 1;

    EconomySlots(const Resolved& opts, const CancelToken& stop, const EconomyCalls& calls, EconomyCopy& copy, EconomyFlights& flights, EconomyFillStore& fills,
        EconomyChanges& changes, std::function<EconomyInventory()> readInventory);

    SlotFillResult fill(int index, const std::string& itemKey, const std::string& group);
    /// Before an inventory read: the fills that expired go, each pending fill nobody is running is sent once more.
    void beforeRead(const std::string& owner);

private:
    struct Running
    {
        std::string itemKey;
        std::mutex mutex;
        std::condition_variable ended;
        bool done = false;
        std::optional<SlotFillResult> result;
        std::exception_ptr error;
    };

    /// Takes the right to run the fill of `id`; without it (`mine` false) the one returned is the fill that already runs.
    std::shared_ptr<Running> claim(const std::string& id, const std::string& itemKey, bool& mine);
    void release(const std::string& id, const std::shared_ptr<Running>& running, std::optional<SlotFillResult> result, std::exception_ptr error);
    /// Runs `run` as the fill of `id`: a fill of the same item that runs already is joined (its answer is shared), one of another item is waited for first.
    SlotFillResult tracked(const std::string& id, const std::string& itemKey, const std::function<SlotFillResult()>& run);
    void resumePending(const std::string& owner);
    void dropExpired(const std::string& owner);
    /// Removes the fill `requestId`; `tellIt`: the handler hears the copy again without the slot's pending mark.
    void dropPending(const std::string& owner, const std::string& requestId, bool tellIt);
    SlotFillResult fillOnce(const std::string& owner, const std::string& group, int index, const std::string& itemKey);
    /// A fill of this slot that has no known end yet is sent again as it was, never as a new request.
    std::optional<SlotFillResult> finishEarlier(const std::string& owner, const Json& earlier, const std::string& itemKey);
    /// Sends the fill described by `fill` until the server's terminal answer is known: a result or a refusal (4xx). The fill is already in
    /// the store BEFORE its first send and removed on the terminal answer. A failure that may have reached the server sends the same request
    /// again after a wait, up to `maxSends` sends (the server answers the stored result when it processed an earlier send, and performs the
    /// fill when none arrived). A player who signed out meanwhile ends it: the fill is dropped. A fill past the age limit is not sent,
    /// whatever the send count: the age is checked before every send. `resumed`: the fill was found in the store, not made by this call.
    SlotFillResult sendFill(const std::string& owner, const Json& fill, bool resumed, std::size_t maxSends);
    /// One send of `fill` and what its answer does to the kept copy.
    SlotFillResult sendOnce(const std::string& owner, const Json& fill);

    const Resolved& opts_;
    CancelToken stop_;
    const EconomyCalls& calls_;
    EconomyCopy& copy_;
    EconomyFlights& flights_;
    EconomyFillStore& fills_;
    EconomyChanges& changes_;
    std::function<EconomyInventory()> readInventory_;
    std::mutex fillsMutex_;
    std::map<std::string, std::shared_ptr<Running>> running_;
};
}  // namespace krtu::detail
