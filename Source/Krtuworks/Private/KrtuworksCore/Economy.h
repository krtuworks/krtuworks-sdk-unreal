#pragma once

#include <array>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <exception>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "Api.h"

namespace krtu::detail
{
/// The player's economy in this app and environment (krtuworks-sdk-js/src/economy.ts has the reads and the fill, the Unity
/// package's Economy.cs the same purchase flow): the inventory, the catalog, the purchases, the token fill of a slot, and on
/// Steam the real-money purchase with the overlay's approval. Every call is synchronous and made from the SDK's threads.
class Economy
{
public:
    /// The open session's id; with true, a session is opened first when none is and sessions are wanted.
    using SessionId = std::function<std::optional<std::string>(bool open)>;

    Economy(const Resolved& opts, Api& api, KeyValueStore& store, Identity& identity, SessionId sessionId,
        std::function<bool(const std::string& module)> moduleOn, PlatformPurchases* platform, const CancelToken& stop);

    /// Called with the inventory (and the player it is for) each time a server answer replaced the copy kept on this device.
    void setChangedHandler(std::function<void(const std::string& owner, const EconomyInventory&)> handler);

    EconomyInventory inventory();
    std::optional<EconomyInventory> keptInventory();
    EconomyCatalog catalog();
    Purchase purchaseById(const std::string& id);
    std::vector<Purchase> purchases(int limit);
    SlotFillResult fillSlot(int index, const std::string& itemKey);

    Purchase startPurchase(const std::string& productKey, const std::string& offerId, const std::string& requestId, const std::optional<std::string>& language);
    Purchase sendAuthorization(const std::string& purchaseId, const std::string& steamOrderId, bool authorized);
    Purchase syncPurchase(const std::string& purchaseId);
    Purchase cancelPurchase(const std::string& purchaseId);
    PurchaseResult purchase(const std::string& productKey, const std::string& offerId, const std::optional<std::string>& language);

    /// At a Steam player's arrival: the unfinished purchases this device started are found and settled (see Economy.cpp).
    /// Runs to its end on the calling thread (the client posts it to a worker of its own).
    void recover();

    /// How long the Steam overlay's answer is waited for, and how a processing purchase is followed.
    std::chrono::milliseconds authorizationWait{600000};
    std::chrono::milliseconds pollEvery{2000};
    std::chrono::milliseconds pollFor{60000};
    /// The waits between the launch's searches for a purchase whose first answer never came.
    static constexpr std::array<std::int64_t, 4> searchWaitsMs{5000, 15000, 45000, 120000};
    /// A record is dropped only by an empty search this long after the first empty one.
    static constexpr std::int64_t emptyForMs = 120000;
    /// The device keeps this many unfinished purchase records per player.
    static constexpr std::size_t recordsKept = 4;
    /// The waits before each repeat of a fill whose answer was lost; one more send follows each (the fill stays pending after the last).
    static constexpr std::array<std::int64_t, 5> fillRetryWaitsMs{250, 500, 1000, 2000, 4000};
    static constexpr std::size_t fillSendAttempts = fillRetryWaitsMs.size() + 1;

private:
    std::string player() const;
    void stillOwner(const std::string& owner, int turn) const;
    Answer call(const std::string& owner, std::optional<int> turn, const std::string& path, const std::string& method = "GET",
        std::optional<Json> json = std::nullopt, QueryFields query = {});
    /// The next request number of `owner`'s inventory reads and fills on this device: answers are ordered by when their
    /// requests started, not by when they came back.
    std::int64_t begin(const std::string& owner);
    /// Writes what `build` makes of the kept copy, under the copy's lock, when the answer of request `seq` is newer than the
    /// one the copy holds; gives the inventory the copy holds afterwards and whether this answer was taken.
    std::pair<std::optional<EconomyInventory>, bool> keepIfNewer(const std::string& owner, std::int64_t seq,
        const std::function<std::optional<Json>(const std::optional<Json>&)>& build, bool carryResync = false, bool unsure = false, const std::string& ended = std::string());
    /// Writes a late fill's slot into the kept copy without touching its answer number (only while that slot is still empty at
    /// the version the fill named), and marks the copy for a new read.
    /// A request in flight, kept in the store (shared by every client using it): one that overlapped another may have been
    /// committed by the server in the other order.
    struct FlightRecord
    {
        std::int64_t seq = 0;
        std::int64_t at = 0;
        bool overlapped = false;
        /// A write (a slot fill) succeeded while this request was in flight: a read's answer may predate it.
        bool wrote = false;
    };
    /// How a request ended against the requests in flight beside it.
    struct Verdict
    {
        /// Another request was in flight at any time while this one was.
        bool overlapped = false;
        /// A write succeeded while this request was in flight, or the shared list cannot vouch for it (see `finish`).
        bool wrote = false;
    };
    /// A request whose end was never recorded (its process ended) stops counting as in flight after this long.
    static constexpr std::int64_t kFlightLifetimeMs = 120000;
    std::vector<FlightRecord> flightsOf(const std::string& key);
    void saveFlights(const std::string& key, const std::vector<FlightRecord>& flights);
    /// Takes request `seq` out of the requests in flight. A successful write (`succeeded`) marks every request still in flight as
    /// having had a write finish during it. A request whose entry is gone (another process without a shared lock overwrote the
    /// list, or the entry outlived `kFlightLifetimeMs`) is treated as overlapped and written over: the list cannot vouch for it.
    Verdict finish(const std::string& owner, std::int64_t seq, bool succeeded = false);
    /// `finish` for a caller that holds the owner's lock already.
    Verdict leave(const std::string& owner, std::int64_t seq, bool succeeded);
    /// Ends read `seq` with its answer: whether a write finished during the read and what is done with the answer are decided in
    /// one section of the owner's lock, so a fill that finishes in between can never mark this read too late.
    EconomyInventory answered(const std::string& owner, std::int64_t seq, const Json& raw);
    /// A read answered while a write finished (or that the list cannot vouch for), or while a fill's outcome is unknown, may carry the
    /// view from before the write: it replaces nothing and clears no pending resync, which stays until a read that started after the
    /// last write, and after every unknown fill has ended, has answered.
    /// Without a copy the answer is shown but not kept. The caller holds the owner's lock.
    EconomyInventory setAsideLocked(const std::string& owner, const Json& raw);
    /// `keepIfNewer` for a caller that holds the owner's lock already: the kept answer and whether this one was taken.
    std::pair<std::optional<Json>, bool> keepLocked(const std::string& owner, std::int64_t seq,
        const std::function<std::optional<Json>(const std::optional<Json>&)>& build, bool carryResync);
    /// Tells the handler an answer that was taken and gives the inventory the copy holds (call it without the lock).
    /// `ended`: the fill whose result this answer is, still stored for a moment, is not pending any more.
    std::pair<std::optional<EconomyInventory>, bool> tell(const std::string& owner, const std::pair<std::optional<Json>, bool>& outcome, bool unsure, const std::string& ended = std::string());
    /// The slots whose fill has no known end and may still be sent again (younger than the age limit).
    std::set<int> pendingSlots(const std::string& owner, const std::string& ended = std::string());
    /// Tells the handler the kept copy again, with the slots whose fill is pending as they are now.
    void announce(const std::string& owner);
    /// Removes the pending fills older than the age limit: the server's truth is read instead. The copy is marked to be read again,
    /// so a fill never builds on a view from before a commit the dropped fill may have made.
    void dropExpiredFills(const std::string& owner);
    /// Whether a failed fill may have been committed by the server: anything but a refusal that was answered (4xx) or a failure
    /// before the request was sent. A cut or missing answer, a timeout and a 5xx leave it unknown.
    static bool mayHaveReachedServer(const Error& err);
    void markResync(const std::string& owner);
    /// The fill of one slot that has not ended, shared by whoever asks for the same item meanwhile.
    struct Running
    {
        std::string itemKey;
        std::mutex mutex;
        std::condition_variable ended;
        bool done = false;
        std::optional<SlotFillResult> result;
        std::exception_ptr error;
    };
    /// Takes the right to run the fill of `id`; without it (`mine` false) `running` is the fill that already runs.
    std::shared_ptr<Running> claim(const std::string& id, const std::string& itemKey, bool& mine);
    void release(const std::string& id, const std::shared_ptr<Running>& running, std::optional<SlotFillResult> result, std::exception_ptr error);
    /// Runs `run` as the fill of `id`: a fill of the same item that runs already is joined (its answer is shared), one of another item is waited for first.
    SlotFillResult tracked(const std::string& id, const std::string& itemKey, const std::function<SlotFillResult()>& run);
    /** One step under the store lock: the slot's live pending record, or the new fill chosen from the read copy and written as the slot's only record; or that the copy must be read first. */
    struct FillClaim
    {
        std::optional<Json> pending;
        std::optional<Json> fill;
        bool read;
        bool hadCopy;
    };
    FillClaim claimFill(const std::string& owner, int index, const std::string& itemKey, bool readTried);
    SlotFillResult fillOnce(const std::string& owner, int index, const std::string& itemKey);
    /// The fills whose end is not known, kept for this player and slot in the store: {index, itemKey, emptyVersion, requestId, createdAt}.
    std::vector<Json> storedFills(const std::string& owner);
    /// Those still young enough to be sent again.
    std::vector<Json> pendingFills(const std::string& owner);
    /// Removes the fill `requestId`; `tellIt`: the handler hears the copy again without the slot's pending mark.
    void dropPendingFill(const std::string& owner, const std::string& requestId, bool tellIt);
    /// Sends the fill described by `fill` until the server's terminal answer is known: a result or a refusal (4xx). The fill is already in
    /// the store (`claimFill` wrote it) BEFORE its first send, so a process that dies before any answer leaves it for the next start, and removed on the terminal
    /// answer. A failure that may have reached the server sends the same request again after a wait, up to `maxSends` sends (the server
    /// answers the stored result when it processed an earlier send, and performs the fill when none arrived). A player who signed out
    /// meanwhile ends it: the fill is dropped. A fill past the age limit is not sent, whatever the send count: the age is checked before every send. `resumed`: the fill was found in the store, not made by this call.
    SlotFillResult sendFill(const std::string& owner, const Json& fill, bool resumed, std::size_t maxSends);
    /// One send of `fill` and what its answer does to the kept copy.
    SlotFillResult sendFillOnce(const std::string& owner, const Json& fill);
    /// Sends each pending fill nobody is running once more (a read does this before it reads).
    void resumePendingFills(const std::string& owner);
    void keepFilledSlot(const std::string& owner, const Json& fill, const std::string& emptyVersion);
    std::optional<Json> kept(const std::string& owner);
    /// The kept inventory with a fill's answer written in (the slot, the wallet it charged), built from the copy as it is now.
    static Json patched(const Json& current, const Json& fill);
    void purchaseGate() const;
    Purchase start(const std::string& owner, std::optional<int> turn, const std::string& productKey, const std::string& offerId,
        const std::string& requestId, const std::optional<std::string>& language);
    Purchase sync(const std::string& owner, std::optional<int> turn, const std::string& purchaseId);
    Purchase cancel(const std::string& owner, std::optional<int> turn, const std::string& purchaseId);
    std::vector<Purchase> list(const std::string& owner, std::optional<int> turn, std::optional<int> limit, const std::optional<std::string>& requestId);
    PurchaseResult flow(const std::string& owner, int turn, const std::string& productKey, const std::string& offerId, const std::optional<std::string>& language);
    std::optional<Purchase> sendAuthorizationOnceMore(const std::string& owner, int turn, const Purchase& purchase, bool authorized);
    PurchaseResult finish(const std::string& owner, const std::string& requestId, const Purchase& purchase);
    Json records(const std::string& owner);
    void record(const std::string& owner, const std::string& requestId, const std::optional<Json>& value);
    void updateRecord(const std::string& owner, const std::string& requestId, const std::function<void(Json&)>& change);
    void recoverRecord(const std::string& owner, int turn, const std::string& requestId, Json value, std::set<std::string>& settled);

    const Resolved& opts_;
    Api& api_;
    KeyValueStore& store_;
    Identity& identity_;
    SessionId sessionId_;
    std::function<bool(const std::string&)> moduleOn_;
    PlatformPurchases* platform_;
    CancelToken stop_;
    std::mutex handlerMutex_;
    std::function<void(const std::string&, const EconomyInventory&)> changed_;
    std::mutex flowingMutex_;
    std::set<std::string> flowing_;
    std::mutex recordsMutex_;
    std::mutex fillsMutex_;
    std::map<std::string, std::shared_ptr<Running>> fills_;
};

/// The final statuses a purchase flow ends with.
bool purchaseFinal(const std::string& status);
/// A purchase still on its way (the server can still settle it by asking Steam).
bool purchaseInProgress(const std::string& status);
EconomyInventory inventoryOf(const Json& raw, bool stale, const std::set<int>& pendingSlots = {});
Purchase purchaseOf(const Json& raw);
}  // namespace krtu::detail
