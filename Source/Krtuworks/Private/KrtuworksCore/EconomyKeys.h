#pragma once

#include <mutex>
#include <string>

#include "Infrastructure.h"

namespace krtu::detail
{
/// The names the economy keeps its records under on this device, per player.
class EconomyKeys
{
public:
    EconomyKeys(const std::string& clientId, KeyValueStore& store) : clientId_(clientId), store_(store) {}

    /// The kept inventory; the records that belong to it are this name plus `:applied`, `:resync`, `:seq`, `:flights`, `:fills`.
    std::string of(const std::string& owner) const { return "krtu:" + clientId_ + ":economy:" + owner; }
    /// The device's records of unfinished purchases.
    std::string purchases(const std::string& owner) const { return "krtu:" + clientId_ + ":economy:pending:" + owner; }
    /// One change of a player's kept inventory and the records that belong to it at a time, across clients and processes on one store.
    SharedLock lock(const std::string& owner) const { return NamedLocks::take(of(owner) + ":lock", store_); }

private:
    const std::string& clientId_;
    KeyValueStore& store_;
};
}  // namespace krtu::detail
