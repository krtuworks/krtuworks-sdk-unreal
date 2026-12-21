#include "EconomySlots.h"

#include <chrono>

#include "EconomyParse.h"

namespace krtu::detail
{
using eco::groupOf;
using eco::slotKey;
using eco::text;

EconomySlots::EconomySlots(const Resolved& opts, const CancelToken& stop, const EconomyCalls& calls, EconomyCopy& copy, EconomyFlights& flights, EconomyFillStore& fills,
    EconomyChanges& changes, std::function<EconomyInventory()> readInventory)
    : opts_(opts), stop_(stop), calls_(calls), copy_(copy), flights_(flights), fills_(fills), changes_(changes), readInventory_(std::move(readInventory))
{
}

SlotFillResult EconomySlots::fill(int index, const std::string& itemKey, const std::string& group)
{
    const auto owner = calls_.player();
    return tracked(owner + ":" + slotKey(group, index), itemKey, [this, owner, group, index, &itemKey] { return fillOnce(owner, group, index, itemKey); });
}

void EconomySlots::beforeRead(const std::string& owner)
{
    dropExpired(owner);
    resumePending(owner);
}

// ── One fill at a time per slot ─────────────────────────────────────────

std::shared_ptr<EconomySlots::Running> EconomySlots::claim(const std::string& id, const std::string& itemKey, bool& mine)
{
    std::lock_guard<std::mutex> lock(fillsMutex_);
    const auto found = running_.find(id);
    mine = found == running_.end();
    if (!mine) return found->second;
    auto started = std::make_shared<Running>();
    started->itemKey = itemKey;
    running_[id] = started;
    return started;
}

void EconomySlots::release(const std::string& id, const std::shared_ptr<Running>& running, std::optional<SlotFillResult> result, std::exception_ptr error)
{
    {
        std::lock_guard<std::mutex> lock(fillsMutex_);
        running_.erase(id);
    }
    {
        std::lock_guard<std::mutex> lock(running->mutex);
        running->result = std::move(result);
        running->error = error;
        running->done = true;
    }
    running->ended.notify_all();
}

SlotFillResult EconomySlots::tracked(const std::string& id, const std::string& itemKey, const std::function<SlotFillResult()>& run)
{
    for (;;)
    {
        bool mine = false;
        const auto running = claim(id, itemKey, mine);
        if (!mine)
        {
            std::unique_lock<std::mutex> lock(running->mutex);
            running->ended.wait(lock, [&running] { return running->done; });
            if (running->itemKey != itemKey) continue;
            if (running->error) std::rethrow_exception(running->error);
            return *running->result;
        }
        try
        {
            auto result = run();
            release(id, running, result, nullptr);
            return result;
        }
        catch (...)
        {
            release(id, running, std::nullopt, std::current_exception());
            throw;
        }
    }
}

void EconomySlots::resumePending(const std::string& owner)
{
    for (const auto& fill : fills_.pending(owner, fills_.clockMs()))
    {
        const auto id = owner + ":" + slotKey(groupOf(fill), static_cast<int>(fill["index"].asInt()));
        bool mine = false;
        const auto running = claim(id, text(fill["itemKey"]), mine);
        if (!mine) continue;
        try
        {
            release(id, running, sendFill(owner, fill, true, 1), nullptr);
        }
        catch (...)
        {
            release(id, running, std::nullopt, std::current_exception());
        }
    }
}

void EconomySlots::dropExpired(const std::string& owner)
{
    if (fills_.dropExpired(owner, fills_.clockMs())) changes_.announce(owner);
}

void EconomySlots::dropPending(const std::string& owner, const std::string& requestId, bool tellIt)
{
    fills_.remove(owner, requestId);
    if (tellIt) changes_.announce(owner);
}

// ── The fill itself ─────────────────────────────────────────────────────

std::optional<SlotFillResult> EconomySlots::finishEarlier(const std::string& owner, const Json& earlier, const std::string& itemKey)
{
    std::exception_ptr failure;
    try
    {
        auto result = sendFill(owner, earlier, true, sendAttempts);
        if (text(earlier["itemKey"]) == itemKey) return result;
    }
    catch (...)
    {
        failure = std::current_exception();
    }
    if (failure)
    {
        bool ended = true;
        for (const auto& p : fills_.pending(owner, fills_.clockMs())) ended = ended && text(p["requestId"]) != text(earlier["requestId"]);
        if (text(earlier["itemKey"]) == itemKey || !ended) std::rethrow_exception(failure);
    }
    return std::nullopt;
}

SlotFillResult EconomySlots::fillOnce(const std::string& owner, const std::string& group, int index, const std::string& itemKey)
{
    bool readTried = false;
    for (;;)
    {
        dropExpired(owner);
        const auto step = fills_.claim(owner, group, index, itemKey, readTried, fills_.clockMs());
        if (step.fill) return sendFill(owner, *step.fill, false, sendAttempts);
        if (step.pending)
        {
            if (const auto result = finishEarlier(owner, *step.pending, itemKey)) return *result;
            continue;
        }
        // No copy, or one a fill answered late left unsure: read it first (a read that fails leaves the copy as it is: a stale
        // version is refused without a charge).
        if (step.hadCopy) quietly([this] { readInventory_(); });
        else readInventory_();
        readTried = true;
    }
}

SlotFillResult EconomySlots::sendFill(const std::string& owner, const Json& fill, bool resumed, std::size_t maxSends)
{
    const auto requestId = text(fill["requestId"]);
    // The answer of an earlier send may have been lost: the copy is read again once the end is known.
    bool uncertain = resumed;
    for (std::size_t sent = 1;; ++sent)
    {
        if (!calls_.isPlaying(owner))
        {
            dropPending(owner, requestId, true);
            throw Error("signed_out", "No player is signed in.");
        }
        if (!fills_.young(fill, fills_.clockMs()))
        {
            // Too old to send (a long wait, a sleeping device, a clock set back): the server's truth is read instead.
            dropExpired(owner);
            dropPending(owner, requestId, true);
            // One independent read, never a new send: a game that only listens to the change callback shows the server's state. A failed read keeps the copy marked stale.
            quietly([this] { readInventory_(); });
            throw Error("fill_expired", "The fill is too old to be sent again; the inventory is read for the current state.");
        }
        std::exception_ptr last;
        try
        {
            auto result = sendOnce(owner, fill);
            dropPending(owner, requestId, false);
            if (uncertain || copy_.resyncMarked(owner)) quietly([this] { readInventory_(); });
            return result;
        }
        catch (const Error& err)
        {
            if (!EconomyCalls::mayHaveReachedServer(err))
            {
                dropPending(owner, requestId, true);
                if (uncertain || err.code() == "slot_version_stale") quietly([this] { readInventory_(); });
                throw;
            }
            last = std::current_exception();
        }
        catch (...)
        {
            // Not an answer of the server (the call was cut short on this side): nothing says the fill was not committed.
            last = std::current_exception();
        }
        if (!uncertain)
        {
            uncertain = true;
            copy_.markResync(owner);
            changes_.announce(owner);
        }
        if (sent >= maxSends) std::rethrow_exception(last);
        opts_.delay(std::chrono::milliseconds(retryWaitsMs[sent - 1]), stop_);
    }
}

SlotFillResult EconomySlots::sendOnce(const std::string& owner, const Json& fill)
{
    const auto seq = flights_.begin(owner);
    const auto index = static_cast<int>(fill["index"].asInt());
    const auto group = groupOf(fill);
    const auto path = group == eco::defaultGroup ? "/v1/me/economy/slots/" + std::to_string(index) + "/fill" : "/v1/me/economy/slot-groups/" + group + "/slots/" + std::to_string(index) + "/fill";
    Answer answer;
    try
    {
        answer = calls_.call(owner, std::nullopt, path, "POST",
            Json::object({{"itemKey", fill["itemKey"]}, {"emptyVersion", fill["emptyVersion"]}, {"requestId", fill["requestId"]}}));
    }
    catch (const Error& err)
    {
        // A fill that may have reached the server counts as a write: reads in flight may predate it.
        flights_.finish(owner, seq, EconomyCalls::mayHaveReachedServer(err));
        throw;
    }
    catch (...)
    {
        // Not an answer of the server (the call was cut short on this side): nothing says the fill was not committed.
        flights_.finish(owner, seq, true);
        throw;
    }
    const auto overlapped = flights_.finish(owner, seq, true).overlapped;
    const auto& raw = answer.body();
    SlotFillResult result;
    result.slot = eco::slotOf(raw["slot"], eco::textOrNothing(raw["group"]).value_or(group));
    if (raw["wallet"].isObject()) result.wallet = eco::walletOf(raw["wallet"]);
    result.instanceId = text(raw["instanceId"]);
    result.replayed = eco::yes(raw["replayed"]);
    const auto outcome = changes_.keepIfNewer(owner, seq, [&raw](const std::optional<Json>& current) { return current ? std::optional<Json>(EconomyCopy::patched(*current, raw)) : std::nullopt; },
        true, overlapped, text(fill["requestId"]));
    if (!outcome.second)
    {
        // An answer newer than this fill is in the copy already. The slot this fill filled is written into it (only while the
        // copy still shows that slot empty at the version the fill named); the balance cannot be told (the server's commit order
        // is not the answer order), so the copy is marked for a new read, tried now and again before the next fill.
        changes_.keepFilledSlot(owner, raw, group, text(fill["emptyVersion"]));
    }
    else if (overlapped)
    {
        // Another request of this device was in flight with this one: the server may have committed them in the other order, so this
        // answer's balance can be the older one. The copy is marked and read again (the answer order cannot tell).
        copy_.markResync(owner);
    }
    return result;
}
}  // namespace krtu::detail
