#pragma once

#include <cstdint>
#include <functional>
#include <mutex>
#include <optional>
#include <string>
#include <vector>

#include "ProgressModel.h"
#include "ProgressRules.h"

namespace krtu::detail
{
/// What the game reported and no answer has settled: each player's stats, achievements and scores kept on the device, every report written
/// at once. Per stat at most one op is in flight, frozen with its opId until it has an answer (sent again unchanged after a failure), and the
/// rest waits folded behind it. One change of a player's record at a time, under the named lock of its key (across clients on one store);
/// nothing else is locked inside it. It keeps no state of its own.
class ProgressLedger
{
public:
    ProgressLedger(const Resolved& opts, KeyValueStore& store, ProgressRules& rules, std::function<std::optional<std::string>()> subject)
        : opts_(opts), store_(store), rules_(rules), subject_(std::move(subject))
    {
    }

    /// Reads what the device kept of the stats' kinds and the boards' rules (once).
    void loadRules();
    ProgressState load(const std::string& owner);
    /// Writes `state` (what is empty goes).
    void save(const std::string& owner, ProgressState& state);
    /// The named lock of `owner`'s record.
    SharedLock lockOf(const std::string& owner);
    /// Freezes what waits into ops with ids (one op in flight per stat, achievement and leaderboard); the ops in flight, at most the request's limit.
    std::vector<FrozenOp> freeze(ProgressState& state) const;

    /// `type`: `add` (SUM increase) or `set` (MAX/MIN/LATEST value).
    void report(const std::string& type, const std::string& key, double value);
    void unlock(const std::string& key);
    /// A score for a leaderboard; `details` are 1 to 64 bytes. std::invalid_argument for a key that is none, a value of 10^15 or more, or details of another size.
    void submitScore(const std::string& key, std::int64_t value, const std::optional<std::string>& details);
    /// The platform's own row of the player for a leaderboard, to be sent once as `fromPlatform`.
    void importScore(const std::string& key, std::int64_t value);
    /// How many ops wait for `owner` (in flight or not yet frozen).
    int waiting(const std::string& owner);
    /// Moves `from`'s waiting progress to `to`. Everything that waits for `from` is first frozen into ops with ids and written back; only then do
    /// the ops move, and an op the target already holds is not added again. The target and the source are two writes: a move cut short between
    /// them and run again brings the same ids, so nothing is added twice.
    void move(const std::string& from, const std::string& to);
    /// Forgets everything kept for `owner` (the account is gone).
    void drop(const std::string& owner);

private:
    std::string key(const std::string& owner) const;
    void queueScore(const std::string& boardKey, ScoreContribution contribution);
    /// Freezes everything that waits in `state` into ops with ids (a move's first step); whether anything was.
    bool freezeAll(ProgressState& state) const;

    const Resolved& opts_;
    KeyValueStore& store_;
    ProgressRules& rules_;
    std::function<std::optional<std::string>()> subject_;
};
}  // namespace krtu::detail
