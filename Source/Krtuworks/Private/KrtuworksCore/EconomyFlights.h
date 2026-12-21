#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "EconomyKeys.h"

namespace krtu::detail
{
/// The requests in flight, kept in the store (shared by every client using it): a request that overlapped another may have
/// been committed by the server in the other order. Every change is under the player's lock (`EconomyKeys::lock`).
class EconomyFlights
{
public:
    /// How a request ended against the requests in flight beside it.
    struct Verdict
    {
        /// Another request was in flight at any time while this one was.
        bool overlapped = false;
        /// A write succeeded while this request was in flight, or the shared list cannot vouch for it (see `leave`).
        bool wrote = false;
    };

    EconomyFlights(KeyValueStore& store, const EconomyKeys& keys, const Resolved& opts) : store_(store), keys_(keys), opts_(opts) {}

    /// The next request number of `owner`'s inventory reads and writes on this device: answers are ordered by when their
    /// requests started, not by when they came back. Takes the player's lock.
    std::int64_t begin(const std::string& owner);
    /// Takes request `seq` out of the requests in flight, under the player's lock.
    Verdict finish(const std::string& owner, std::int64_t seq, bool succeeded = false);
    /// `finish` for a caller that holds the player's lock already. A successful write (`succeeded`) marks every request still
    /// in flight as having had a write finish during it. A request whose entry is gone (another process without a shared lock
    /// overwrote the list, or the entry outlived its lifetime) is treated as overlapped and written over: the list cannot vouch for it.
    Verdict leave(const std::string& owner, std::int64_t seq, bool succeeded);

private:
    struct Record
    {
        std::int64_t seq = 0;
        std::int64_t at = 0;
        bool overlapped = false;
        /// A write (a slot fill) succeeded while this request was in flight: a read's answer may predate it.
        bool wrote = false;
    };
    /// A request whose end was never recorded (its process ended) stops counting as in flight after this long.
    static constexpr std::int64_t lifetimeMs = 120000;

    std::vector<Record> load(const std::string& key);
    void save(const std::string& key, const std::vector<Record>& flights);

    KeyValueStore& store_;
    const EconomyKeys& keys_;
    const Resolved& opts_;
};
}  // namespace krtu::detail
