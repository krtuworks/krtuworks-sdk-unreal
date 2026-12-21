#pragma once

#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "Api.h"
#include "OwnerData.h"
#include "ProgressFold.h"
#include "ProgressLedger.h"
#include "ProgressModel.h"
#include "ProgressRules.h"
#include "ProgressSender.h"

namespace krtu::detail
{
/// Stats, achievements and leaderboard scores, the rules of krtuworks-sdk-js/src/progress.ts: progress is never lost and never counted twice.
/// Every report is written to the store at once; per stat at most one op is in flight, frozen with its opId until it has an answer (sent again
/// unchanged after a failure), and the rest waits folded behind it. Ops have no age limit and do not depend on the statistics choice.
///
/// This class builds the parts, wires them and passes the calls on. Mutexes (leaves, nothing is called while one is held): ProgressRules the
/// learned kinds and rules, ProgressSender the refusals the game can read (the wait after a failure is two atomics). The only named lock is the
/// ledger's, per player's record (two in the order of the players' keys for a move): held while the record is read and written and, in the
/// sender, only around those two steps of a round, never while the request is on its way.
class ProgressQueue : public OwnerData
{
public:
    void adoptAnonymous(const std::string& player) override { move(anonOwner, player); }
    void merged(const std::string& previous, const std::string& current) override { move(previous, current); }
    void deleted(const std::string& owner) override { drop(owner); }

    ProgressQueue(const Resolved& opts, KeyValueStore& store, Api& api, std::function<std::optional<std::string>()> subject);

    /// Folds what waits for one stat into as few values as its kind allows (see progressfold::stats).
    static std::vector<Contribution> fold(const std::vector<Contribution>& pending, const std::optional<std::string>& kind) { return progressfold::stats(pending, kind); }
    /// Folds what waits for one leaderboard into as few scores as its upload method allows (see progressfold::scores).
    static std::vector<ScoreContribution> foldScores(const std::vector<ScoreContribution>& pending, const std::optional<BoardRule>& rule)
    {
        return progressfold::scores(pending, rule);
    }

    /// Learns the stats' kinds (from `GET /v1/me/progress`): what waits folds tighter from now on.
    void learnKinds(const std::vector<std::pair<std::string, std::string>>& stats);
    /// Learns the boards' rules (from `GET /v1/me/leaderboards`): what waits folds from now on.
    void learnBoards(const std::vector<std::pair<std::string, BoardRule>>& boards);
    /// `type`: `add` (SUM increase) or `set` (MAX/MIN/LATEST value).
    void report(const std::string& type, const std::string& key, double value);
    void unlock(const std::string& key);
    /// A score for a leaderboard; `details` are 1 to 64 bytes. std::invalid_argument for a key that is none, a value of 10^15 or more, or details of another size.
    void submitScore(const std::string& key, std::int64_t value, const std::optional<std::string>& details);
    /// The platform's own row of the player for a leaderboard, to be sent once as `fromPlatform`.
    void importScore(const std::string& key, std::int64_t value);
    /// How many ops wait for `owner` (in flight or not yet frozen).
    int waiting(const std::string& owner);
    /// Moves `from`'s waiting progress to `to` (the first player after anon play, or a merge target); see ProgressLedger::move.
    void move(const std::string& from, const std::string& to);
    /// Sends the signed-in player's ops until nothing waits or a send fails (see ProgressSender).
    ProgressFlushResult flush();
    void resetBackoff();
    std::vector<ProgressRefusal> refusals() const;
    /// Forgets everything kept for `owner` (the account is gone).
    void drop(const std::string& owner);

private:
    ProgressRules rules_;
    ProgressLedger ledger_;
    ProgressSender sender_;
};
}  // namespace krtu::detail
