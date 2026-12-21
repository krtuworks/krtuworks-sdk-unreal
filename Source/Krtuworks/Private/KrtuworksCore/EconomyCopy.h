#pragma once

#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <utility>

#include "EconomyKeys.h"

namespace krtu::detail
{
/// The inventory kept on this device for each player, the number of the answer it holds and the mark that it must be read
/// again. Every change is made by a caller that holds the player's lock (`EconomyKeys::lock`) unless it says it takes it.
class EconomyCopy
{
public:
    EconomyCopy(KeyValueStore& store, const EconomyKeys& keys, const Resolved& opts) : store_(store), keys_(keys), opts_(opts) {}

    /// The kept copy as stored: the money and the season names of the answer that wrote it (what a fill is built on).
    std::optional<Json> kept(const std::string& owner);
    /// The kept copy as this client's language reads it: the copy's money, the season names of its own language.
    Json shown(const std::string& owner, const Json& kept);
    /// Writes what `build` makes of the kept copy when the answer of request `seq` is newer than the one the copy holds; gives
    /// the copy as this client's language reads it afterwards and whether this answer was taken. `answer`: the server's answer of a read, whose
    /// season names are kept under this client's language even when the answer is too old to replace the copy; a fill's result has none.
    std::pair<std::optional<Json>, bool> keepLocked(const std::string& owner, std::int64_t seq,
        const std::function<std::optional<Json>(const std::optional<Json>&)>& build, bool carryResync, const Json* answer);
    void put(const std::string& owner, const Json& copy);
    bool resyncMarked(const std::string& owner);
    /// The copy is marked to be read again (always, whether or not there is one).
    void setResync(const std::string& owner);
    /// The same, only when there is a copy; takes the player's lock.
    void markResync(const std::string& owner);
    void markResyncLocked(const std::string& owner);
    /// The kept inventory with a fill's answer written in (the slot, the wallet it charged), built from the copy as it is now.
    static Json patched(const Json& current, const Json& fill);

private:
    KeyValueStore& store_;
    const EconomyKeys& keys_;
    const Resolved& opts_;

    /// The season names of every language an answer was read in (each with the request number it came from), or nothing for a copy written before names were kept per language.
    std::optional<Json> names(const std::string& owner);
    Json shownWith(const Json& kept, const std::optional<Json>& names) const;
    std::string tag() const { return opts_.locale.value_or(""); }
};
}  // namespace krtu::detail
