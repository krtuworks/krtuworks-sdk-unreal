#pragma once

#include <atomic>
#include <cstdint>
#include <functional>
#include <mutex>
#include <optional>
#include <string>
#include <utility>

#include "Api.h"
#include "OwnerData.h"

namespace krtu::detail
{
/// The player's choice to take part in the statistics (one per player on this device, kept in the store and read from
/// the server). Every read, every set and every change of player moves `turn_` under `mutex_`: a read that was
/// overtaken leaves the choice alone, and its save is made under the same lock as its check, so a later choice's save is
/// never overtaken by it.
///
/// Locks: `mutex_` guards `turn_`, `consentKnown_`, `consentVersion_` and every write of `optedOut_` and of the choice's
/// keys in the store. While it is held `key()` asks who plays (the identity's state mutex, a leaf) and the store is
/// written (its own mutex, a leaf); nothing else is taken, and nothing is called out.
class StatsConsent : public OwnerData
{
public:
    /// The choice made before anybody signed in stays the anonymous owner's, and a merged account's stays its own.
    void adoptAnonymous(const std::string&) override {}
    void merged(const std::string&, const std::string&) override {}
    void deleted(const std::string& owner) override { removeUnder(store_, keyOf(owner)); }

    StatsConsent(const Resolved& opts, KeyValueStore& store, Api& api, std::function<std::optional<std::string>()> subject, std::function<bool()> someonePlays);

    /// Reads the choice from this device, then from the server for a player who plays.
    void read();
    /// The server's answer, after reading it again.
    bool get();
    /// Saves the choice for the player who made it: one who signed in meanwhile keeps their own.
    void set(bool optOut);
    bool optedOut() const { return optedOut_.load(); }
    /// What the announcement events carry: whether the choice is known on this device (and its value as the opposite), and its version.
    std::pair<bool, std::optional<std::int64_t>> forAnnouncements();
    /// The next player starts on the app's own values.
    void forget();

private:
    std::string key() const;
    std::string keyOf(const std::string& owner) const;

    const Resolved& opts_;
    KeyValueStore& store_;
    Api& api_;
    std::function<std::optional<std::string>()> subject_;
    std::function<bool()> someonePlays_;
    std::atomic<bool> optedOut_{false};
    std::mutex mutex_;
    std::uint64_t turn_ = 0;
    bool consentKnown_ = false;
    std::optional<std::int64_t> consentVersion_;
};
}  // namespace krtu::detail
