#pragma once

#include <atomic>
#include <cstdint>
#include <functional>
#include <map>
#include <mutex>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "Api.h"
#include "OwnerData.h"

namespace krtu::detail
{
class EventLog;
struct EventChunk;
}

namespace krtu::detail
{
/// An event as `/v1/events` takes it.
struct WireEvent
{
    std::string id;
    std::string type;
    std::string createdAt;
    std::string launchId;
    std::int64_t monotonicMs = 0;
    std::optional<std::int64_t> serverOffsetMs;
    std::optional<std::string> sessionId;
    std::optional<std::string> build;
    std::optional<int> schemaVersion;
    std::optional<EventPosition> position;
    std::optional<Json> data;

    Json toJson() const;
    static std::optional<WireEvent> fromJson(const Json& json);
};

/// A batch frozen before its first send: the same id always carries the same platform, build and events.
struct FrozenBatch
{
    std::string batchId;
    std::string platform;
    std::string build;
    std::vector<WireEvent> events;
    /// How many times in a row the server refused it with an error of its own.
    int failures = 0;
};

/// One event refused alone with a server error: how often, and when last.
struct EventSuspect
{
    int fails = 0;
    std::int64_t at = 0;
};

struct EventQueueState
{
    std::vector<WireEvent> pending;
    std::optional<FrozenBatch> batch;
    /// Events dropped here (queue full, too old, refused); the count is reported once with an error event.
    std::int64_t dropped = 0;
    std::int64_t reported = 0;
    /// After the server refused a batch for good: the most events the next batches carry, while the one it chokes on is looked for.
    std::optional<std::size_t> limit;
    /// Events refused alone with a server error, by id.
    std::map<std::string, EventSuspect> suspects;
    /// When the server last answered a batch of this queue.
    std::optional<std::int64_t> okAt;

    Json toJson() const;
    static EventQueueState fromJson(const Json& json);
};

/// What `freeze` took: the new batch (none when nothing waits) and the step that removes what it read from the stored records.
struct FrozenTake
{
    std::optional<FrozenBatch> batch;
    std::function<void()> commit = [] {};
};

/// Telemetry events, the rules of krtuworks-sdk-js/src/events.ts: every
/// event is made with its id and bound to the player it is about (`anon` before any account; that queue goes
/// to the first player). Queued events are written to the store before they are sent; a batch is frozen
/// before its first send and sent again unchanged after a failure (the server hashes platform + build +
/// events); each event's answer is read on its own: accepted, duplicate and rejected leave the queue, retry
/// goes back with its id into a new batch.
class EventQueue : public OwnerData
{
public:
    void adoptAnonymous(const std::string& player) override { move(anonOwner, player); }
    void merged(const std::string& previous, const std::string& current) override { move(previous, current); }
    void deleted(const std::string& owner) override { drop(owner); }

    static constexpr const char* anon = anonOwner;

    EventQueue(const Resolved& opts, KeyValueStore& store, Clock& clock, Api& api, std::function<std::optional<std::string>()> subject);

    /// Makes an event now, for whoever plays now. Kept in memory until the next persist (at most a second
    /// later on the background loop).
    WireEvent add(const std::string& type, const std::optional<Json>& data, const std::optional<EventPosition>& position, const std::optional<std::string>& sessionId,
                  const std::optional<int>& schemaVersion);
    /// Whether events wait in memory for the store.
    bool persistDue() const;
    /// Writes the events made since the last write; drops the oldest when the queue is full or too old.
    void persist();
    /// Events waiting for `owner` (written and not yet written).
    int size(const std::string& owner);
    /// Moves `from`'s queue to `to`: the events made before any account go to the first player; a merged
    /// account's go to the one it went into (the server counts each event once by its id, and a batch it
    /// took under the old account answers the same under the new one).
    void move(const std::string& from, const std::string& to);
    /// Sends the signed-in player's queue, batch by batch, until it is empty or a send fails (the frozen
    /// batch then waits, unchanged, for the next flush).
    FlushResult flush(bool errorsOn, int maxBatches = 20);
    /// Lets the next flush try at once (back online, or the player changed).
    void resetBackoff();
    /// Forgets everything kept for `owner` (the account is gone).
    void drop(const std::string& owner);

private:
    std::string key(const std::string& owner) const;
    /// The queue's own record: the frozen batch, the counts, and the events in front of the stored records.
    EventQueueState load(const std::string& owner);
    /// The whole queue in one state (the events in front and every stored record, in order): for the rare moves, not the hot paths.
    EventQueueState loadAll(const std::string& owner);
    void save(const std::string& owner, const EventQueueState& state);
    /// Removes everything of `owner`'s queue.
    void erase(const std::string& owner);
    /// After a write: looks at an older version's record once, merges small records, and cuts the queue when it nears its limit.
    void keepUp(const std::string& owner, EventLog& log);
    /// Moves the events in front of the queue beyond what a batch takes into stored records placed before the others.
    bool spill(EventQueueState& state, EventLog& log) const;
    /// Cuts the oldest events when the whole queue is over its limit, down to a little under it.
    void shed(const std::string& owner, EventLog& log, const std::vector<EventChunk>& chunks);
    /// Drops what is past the age limit (by the server's clock: an event's own time corrected by the offset known when
    /// it was made), then the oldest past the count and size limits.
    void trim(EventQueueState& state) const;
    /// Whether the event is past the age limit.
    bool tooOld(const WireEvent& event, std::int64_t oldest) const;
    /// Takes the oldest events (in front of the queue, then the stored records) into a new batch. The stored records are changed only by `commit`,
    /// after the caller has kept the batch, so a crash in between sends an event twice at worst.
    FrozenTake freeze(EventQueueState& state, EventLog& log, std::size_t limit) const;
    std::optional<WireEvent> droppedNotice(EventQueueState& state, bool errorsOn) const;
    std::string sendBatch(const std::string& owner, const FrozenBatch& batch, FlushResult& result);
    void unfreeze(const std::string& owner, const FrozenBatch& batch);
    std::string failed(const std::string& owner, const FrozenBatch& batch, const Error& err);

    const Resolved& opts_;
    KeyValueStore& store_;
    Clock& clock_;
    Api& api_;
    std::function<std::optional<std::string>()> subject_;
    mutable std::mutex bufferMutex_;
    std::vector<std::pair<std::string, WireEvent>> buffer_;
    /// A time later than every one this queue stamped before, even inside one millisecond: "after" in the isolation rules means after.
    std::int64_t stamp();

    /// Sorts after every record id this queue made before, even inside one millisecond.
    std::string chunkId();
    EventLog logOf(const std::string& owner);

    std::atomic<std::int64_t> stamped_{0};
    std::atomic<std::int64_t> chunked_{0};
    /// Owners whose record from an older SDK version was looked at in this process.
    std::set<std::string> adopted_;
    std::mutex adoptedMutex_;
    std::atomic<std::int64_t> notBefore_{0};
    std::atomic<std::int64_t> backoffMs_{0};
};
}  // namespace krtu::detail
