#pragma once

#include <functional>
#include <optional>
#include <string>

#include "EconomyKeys.h"

namespace krtu::detail
{
/// The device's records of unfinished purchases (one per request id, the newest few kept): what a launch needs to find a purchase
/// whose first answer never came. Each change reads the player's records and writes them back under one named section (`NamedLocks::take`), held in this process and in every process that shares the store.
class EconomyRecords
{
public:
    /// The device keeps this many unfinished purchase records per player.
    static constexpr std::size_t kept = 4;

    EconomyRecords(KeyValueStore& store, const EconomyKeys& keys) : store_(store), keys_(keys) {}

    Json all(const std::string& owner);
    /// Writes the record of `requestId`, or removes it when `value` is nothing.
    void put(const std::string& owner, const std::string& requestId, const std::optional<Json>& value);
    /// Changes the record of `requestId` when there is one.
    void update(const std::string& owner, const std::string& requestId, const std::function<void(Json&)>& change);

private:
    KeyValueStore& store_;
    const EconomyKeys& keys_;
};
}  // namespace krtu::detail
