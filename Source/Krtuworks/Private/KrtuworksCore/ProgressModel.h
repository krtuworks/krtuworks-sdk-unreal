#pragma once

#include <map>
#include <optional>
#include <string>
#include <vector>

#include "Api.h"

namespace krtu::detail
{
struct FrozenOp
{
    std::string opId;
    /// `stat`, `unlock` or `score`.
    std::string type;
    std::string key;
    std::optional<double> value;
    /// Score ops only: base64 of 1 to 64 bytes the game keeps with the score.
    std::optional<std::string> details;
    /// Score ops only: the platform's own row of the player.
    bool fromPlatform = false;

    Json toJson() const;
};

/// A value the game reported and not yet frozen into an op: an increase (`add`), or a value to keep (`set`).
struct Contribution
{
    std::string op = "add";
    double value = 0;
};

/// A score the game submitted (or the platform's own row, `fromPlatform`) and not yet frozen into an op.
struct ScoreContribution
{
    double value = 0;
    /// Base64 of the details bytes.
    std::optional<std::string> details;
    bool fromPlatform = false;
};

/// What folding a leaderboard's waiting scores needs, from `GET /v1/me/leaderboards`: `sortOrder` is `ASC` or
/// `DESC`, `uploadMethod` is `KEEP_BEST` or `FORCE_UPDATE`.
struct BoardRule
{
    std::string sortOrder;
    std::string uploadMethod;
};

struct StatEntry
{
    std::vector<FrozenOp> inFlight;
    std::vector<Contribution> pending;
};

struct UnlockEntry
{
    std::vector<FrozenOp> inFlight;
    bool pending = false;
};

struct ScoreEntry
{
    std::vector<FrozenOp> inFlight;
    std::vector<ScoreContribution> pending;
};

/// Per stat, achievement or leaderboard: the ops frozen with their ids (normally one; a merge can bring a second) and what waits behind them.
struct ProgressState
{
    std::map<std::string, StatEntry> stats;
    std::map<std::string, UnlockEntry> unlocks;
    std::map<std::string, ScoreEntry> scores;

    Json toJson() const;
    static ProgressState fromJson(const Json& json);
};

/// The ops as the request carries them.
Json opsJson(const std::vector<FrozenOp>& ops);
}  // namespace krtu::detail
