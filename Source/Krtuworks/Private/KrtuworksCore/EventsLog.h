#pragma once

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include "Events.h"

namespace krtu::detail
{
/// One stored record of waiting events: what its key says (id, level, how many events, how many bytes) is known without reading it.
struct EventChunk
{
    std::string key;
    /// Sorts the records into the order their events were made; a merged record keeps the id of its oldest.
    std::string id;
    int level = 0;
    std::int64_t count = 0;
    std::int64_t bytes = 0;
};

enum class EventVerdict
{
    Take,
    Drop,
    Stop
};

/// What a walk over the stored records found. Nothing is changed until `commit` runs.
struct EventsRead
{
    std::vector<WireEvent> taken;
    std::int64_t dropped = 0;
    std::function<void()> commit = [] {};
};

/// The waiting events of one queue that were written after the queue's own record, one stored record per write (key
/// `<queueKey>:p:<id>:<level>:<count>:<bytes>`). A write costs what it adds; records of one level are merged `eventsMergeAt` at a time into one of
/// the next, so each event is rewritten about once per level and the number of records stays small. Callers hold the queue's lock.
class EventLog
{
public:
    /// How many records of one level are merged into one of the next level.
    static constexpr int eventsMergeAt = 8;

    EventLog(KeyValueStore& store, std::string queueKey);

    /// An event's size as the limits count it.
    static std::int64_t sizeOf(const WireEvent& event);
    /// The records in the order of their events (a key that does not read as a record is left out).
    std::vector<EventChunk> list();
    /// Writes `events` as one new record after everything waiting.
    void append(const std::vector<WireEvent>& events, const std::string& id);
    /// Writes `events` as records placed before every other, in order (`first` makes the ids of this call sort among themselves); they start a level up, being old and large.
    void prepend(const std::vector<WireEvent>& events, int first);
    std::vector<WireEvent> read(const EventChunk& chunk);
    void remove(const std::vector<EventChunk>& chunks);
    /// Reads the events from the front, one record at a time, and asks `decide` about each: Take gives it to the caller, Drop discards it (counted),
    /// Stop ends the walk and leaves it and everything after it. Nothing is changed yet: `commit` deletes the records read to their end and rewrites
    /// the one left part way, so the caller can keep what it took somewhere safe first (a cut-short commit leaves events in both places, and the
    /// server counts an id once).
    EventsRead consume(const std::vector<EventChunk>& chunks, const std::function<EventVerdict(const WireEvent&)>& decide);
    /// Merges the oldest `eventsMergeAt` records of the lowest level that holds that many, until no level does.
    void compact();
    /// Every event of every record, in order, each id once (a record written twice by a cut-short rewrite counts once).
    std::vector<WireEvent> readAll(const std::vector<EventChunk>& chunks);
    /// The records to merge now: the oldest `eventsMergeAt` of the lowest level that has that many (none if no level does).
    static std::vector<EventChunk> mergeGroup(const std::vector<EventChunk>& chunks);

private:
    std::string prefix() const;
    std::string keyOf(const std::string& id, int level, std::int64_t count, std::int64_t bytes) const;
    std::optional<EventChunk> parse(const std::string& key) const;
    void put(const std::string& id, int level, const std::vector<WireEvent>& events);
    /// Replaces a record's events (the key says how many there are, so it changes): written first, the old key deleted after.
    void rewrite(const EventChunk& chunk, const std::vector<WireEvent>& events);

    KeyValueStore& store_;
    std::string queueKey_;
};
}  // namespace krtu::detail
