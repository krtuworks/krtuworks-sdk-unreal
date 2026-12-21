#pragma once

#include <optional>
#include <string>
#include <vector>

#include "ProgressModel.h"

namespace krtu::detail::progressfold
{
/// A value of 10^15 or more is never a stat value, a score or a folded sum.
constexpr double maxValue = 1e15;

/// Folds what waits for one stat into as few values as its kind allows: SUM adds, MAX keeps the largest, MIN the smallest, LATEST the last.
/// A stat whose kind is not known yet only folds its runs of increases; values to keep wait one by one, in order.
std::vector<Contribution> stats(const std::vector<Contribution>& pending, const std::optional<std::string>& kind);

/// Folds what waits for one leaderboard into as few scores as its upload method allows: KEEP_BEST keeps the better one (DESC the larger, ASC
/// the smaller; an equal score keeps the earlier, as the server keeps the stored one), FORCE_UPDATE the last. A board whose rule is not known
/// folds nothing: every score waits, in order. A platform's own row (`fromPlatform`) never folds with another score: the server treats it apart.
std::vector<ScoreContribution> scores(const std::vector<ScoreContribution>& pending, const std::optional<BoardRule>& rule);
}  // namespace krtu::detail::progressfold
