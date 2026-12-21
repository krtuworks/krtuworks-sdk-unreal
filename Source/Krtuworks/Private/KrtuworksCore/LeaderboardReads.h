#pragma once

#include <optional>
#include <string>
#include <vector>

#include "Progress.h"

namespace krtu::detail
{
/// The leaderboards the server keeps, read: the boards (whose rules the score queue learns), a board's entries, and the
/// finished periods of a board that resets. No state and no lock.
class LeaderboardReads
{
public:
    LeaderboardReads(const Resolved& opts, Api& api, ProgressQueue& progress);

    std::vector<LeaderboardView> boards(const std::optional<std::string>& locale);
    LeaderboardPage entries(const std::string& boardKey, const std::string& scope, int limit, int offset, const std::optional<std::string>& period);
    LeaderboardPeriods periods(const std::string& boardKey, int limit, int offset);

private:
    const Resolved& opts_;
    Api& api_;
    ProgressQueue& progress_;
};
}  // namespace krtu::detail
