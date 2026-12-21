#pragma once

#include <map>
#include <mutex>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "ProgressModel.h"

namespace krtu::detail
{
/// What the server said about how stats and leaderboards fold (a stat's kind, a board's sort order and upload method), kept on the device so
/// that what waits folds the same way offline. `mutex_` guards both maps and is a leaf.
class ProgressRules
{
public:
    ProgressRules(const Resolved& opts, KeyValueStore& store) : opts_(opts), store_(store) {}

    /// Learns the stats' kinds (from `GET /v1/me/progress`): what waits folds tighter from now on.
    void learnKinds(const std::vector<std::pair<std::string, std::string>>& stats);
    /// Learns the boards' rules (from `GET /v1/me/leaderboards`): what waits folds from now on.
    void learnBoards(const std::vector<std::pair<std::string, BoardRule>>& boards);
    /// Reads what the device kept (once).
    void loadKinds();
    void loadBoards();
    std::optional<std::string> kindOf(const std::string& statKey) const;
    std::optional<BoardRule> ruleOf(const std::string& boardKey) const;

private:
    std::string kindsKey() const;
    std::string boardsKey() const;

    const Resolved& opts_;
    KeyValueStore& store_;
    mutable std::mutex mutex_;
    std::map<std::string, std::string> kinds_;
    bool kindsLoaded_ = false;
    std::map<std::string, BoardRule> boards_;
    bool boardsLoaded_ = false;
};
}  // namespace krtu::detail
