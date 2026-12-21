#pragma once

#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "KrtuworksCore/Store.h"

namespace krtu::detail
{
/// The one list of the key families that belong to one owner. The key is `krtu:<clientId>:<family><owner>` and the owner ends at the next `:` (a queue's
/// records follow it). A new queue of what the device keeps for a player is a line in `OwnerKeys.cpp`, and a test fails while it is missing: the fence of an
/// erasure and the sweep of what a deleted account left know an owner's data only by this list.
namespace ownerkeys
{
/// A stored record that holds the lines of several owners under one key (a ledger that waits to be sent), so no key names an owner and the families above
/// cannot find its owner's data. The module that keeps the record declares how one owner's lines are taken out of it; the erasure and the sweep do it under
/// the record's own lock, the one every writer of the record takes. A new record of this kind is a line in `sharedRecords()` (`OwnerKeys.cpp`).
struct SharedRecord
{
    /// The key after the client prefix.
    std::string family;
    /// The record's text without the lines of the owners `gone` says yes to: the text itself when none is theirs (or it cannot be read), nothing when no line is left.
    std::function<std::optional<std::string>(const std::string& raw, const std::function<bool(const std::string&)>& gone)> without;

    std::string keyOf(const std::string& clientId) const;
    /// The section every change of the record is made in (in this process and in every process that shares the store).
    std::string lockOf(const std::string& clientId) const;
};
/// The records that hold the lines of several owners.
const std::vector<SharedRecord>& sharedRecords();
/// Takes the lines of the owners `gone` says yes to out of every shared record, each under its own lock; a record with no line left is removed.
void removeFromSharedRecords(KeyValueStore& store, const std::string& clientId, const std::function<bool(const std::string&)>& gone);
/// The family of a lane's save counter: `uploadOrder:<JSON list: owner, slot, device>`.
constexpr const char* uploadOrderFamily = "uploadOrder:";
/// What every key of one SDK instance starts with.
std::string clientPrefix(const std::string& clientId);
/// Where the permanent mark "this account is erased" of an owner is kept (a prefix; the name is a hash, so the store keeps no id of the deleted account).
std::string erasedPrefix(const std::string& clientId);
/// The families whose key names the owner, as key prefixes (the owner is not yet appended); where one starts another (`economy:`, `economy:pending:`) the longer one is read.
std::vector<std::string> keyPrefixes(const std::string& clientId);
/// The families whose key does not name the owner: the record carries it as `"owner":"..."`.
std::vector<std::string> recordPrefixes(const std::string& clientId);
/// The families whose key carries the owner inside a JSON text after the prefix (see `jsonKeyFamilies` in `OwnerKeys.cpp`), as key prefixes.
std::vector<std::string> jsonKeyPrefixes(const std::string& clientId);
/// Whether the owner of the record under `key` is only in the record.
bool ownedByRecord(const std::string& clientId, const std::string& key);
/// The owner a key names (in a plain family, or inside the JSON of a family that holds it so), or nothing when it is not of an owner's family (or the owner is the anonymous one: it is never erased).
std::optional<std::string> ownerOfKey(const std::string& clientId, const std::string& key);
/// The owner a write is made for (its key names it, or its record does), or nothing when it names none: a write that names no owner costs no look at the store.
std::optional<std::string> ownerOfWrite(const std::string& clientId, const std::string& key, const std::string& value);
}  // namespace ownerkeys
}  // namespace krtu::detail
