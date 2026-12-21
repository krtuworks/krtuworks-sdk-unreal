#pragma once

#include <optional>
#include <set>
#include <string>
#include <vector>

#include "EconomyCopy.h"

namespace krtu::detail
{
/// The slot fills whose end is not known, kept for each player: {index, group (absent: the default group), itemKey,
/// emptyVersion, requestId, createdAt}. A fill is written BEFORE its first send, so a process that dies before any answer leaves it
/// for the next start. Every change is under the player's lock (`EconomyKeys::lock`) unless it says it takes it.
class EconomyFillStore
{
public:
    /// One step under the player's lock: the slot's live pending record, or the new fill chosen from the read copy and written as the
    /// slot's only record; or that the copy must be read first.
    struct Claim
    {
        std::optional<Json> pending;
        std::optional<Json> fill;
        bool read;
        bool hadCopy;
    };

    EconomyFillStore(KeyValueStore& store, const EconomyKeys& keys, EconomyCopy& copy, const Resolved& opts) : store_(store), keys_(keys), copy_(copy), opts_(opts) {}

    /// The host's wall clock. Read before a lock is taken, never under one, and handed to the calls below as `now`.
    std::int64_t clockMs() const;
    /// Whether `fill` is younger than the age limit at `now` (a record made in the future, the device clock set back, is expired too).
    bool young(const Json& fill, std::int64_t now) const;
    std::vector<Json> stored(const std::string& owner);
    /// Those still young enough to be sent again.
    std::vector<Json> pending(const std::string& owner, std::int64_t now);
    /// The slots (`group/index`) whose fill has no known end and may still be sent again; `ended`: the fill whose result is
    /// being told, still stored for a moment, is not pending any more.
    std::set<std::string> pendingSlots(const std::string& owner, std::int64_t now, const std::string& ended = std::string());
    Claim claim(const std::string& owner, const std::string& group, int index, const std::string& itemKey, bool readTried, std::int64_t now);
    /// Removes the fill `requestId` (takes the lock).
    void remove(const std::string& owner, const std::string& requestId);
    /// Removes the pending fills older than the age limit: the server's truth is read instead. The copy is marked to be read again,
    /// so a fill never builds on a view from before a commit the dropped fill may have made. Whether any went.
    bool dropExpired(const std::string& owner, std::int64_t now);

private:
    void write(const std::string& key, const Json& fills, std::size_t count);

    KeyValueStore& store_;
    const EconomyKeys& keys_;
    EconomyCopy& copy_;
    const Resolved& opts_;
};
}  // namespace krtu::detail
