#include "LeaderboardReads.h"

#include <stdexcept>

namespace krtu::detail
{
LeaderboardReads::LeaderboardReads(const Resolved& opts, Api& api, ProgressQueue& progress) : opts_(opts), api_(api), progress_(progress)
{
}

std::vector<LeaderboardView> LeaderboardReads::boards(const std::optional<std::string>& locale)
{
    PlayerCall call;
    call.query = {{"locale", locale ? locale : opts_.locale}};
    const auto answer = api_.player("/v1/me/leaderboards", call);
    std::vector<LeaderboardView> views;
    std::vector<std::pair<std::string, BoardRule>> rules;
    for (const auto& item : answer.body()["leaderboards"].items())
    {
        if (!item.isObject()) continue;
        views.push_back(LeaderboardView::fromJson(item));
        const auto& board = views.back();
        if (board.uploadMethod && !board.sortOrder.empty()) rules.emplace_back(board.key, BoardRule{board.sortOrder, *board.uploadMethod});
    }
    progress_.learnBoards(rules);
    return views;
}

LeaderboardPage LeaderboardReads::entries(const std::string& boardKey, const std::string& scope, int limit, int offset, const std::optional<std::string>& period)
{
    if (period && period->empty()) throw std::invalid_argument("period is the key of a finished period, or nothing");
    if (!isStatKey(boardKey)) throw std::invalid_argument("\"" + boardKey + "\" is not a leaderboard key");
    if (scope != "global" && scope != "around") throw std::invalid_argument("scope is global or around");
    if (limit < 1 || limit > 100) throw std::invalid_argument("limit is 1 to 100");
    if (offset < 0 || (scope == "around" && offset != 0)) throw std::invalid_argument("offset is 0 or more, and 0 for the around scope");
    PlayerCall call;
    call.query = {{"scope", scope}, {"limit", std::to_string(limit)}, {"offset", std::to_string(offset)}, {"period", period}};
    return LeaderboardPage::fromJson(api_.player("/v1/leaderboards/" + boardKey + "/entries", call).body());
}

LeaderboardPeriods LeaderboardReads::periods(const std::string& boardKey, int limit, int offset)
{
    if (!isStatKey(boardKey)) throw std::invalid_argument("\"" + boardKey + "\" is not a leaderboard key");
    if (limit < 1 || limit > 100) throw std::invalid_argument("limit is 1 to 100");
    if (offset < 0) throw std::invalid_argument("offset is 0 or more");
    PlayerCall call;
    call.query = {{"limit", std::to_string(limit)}, {"offset", std::to_string(offset)}};
    return LeaderboardPeriods::fromJson(api_.player("/v1/leaderboards/" + boardKey + "/periods", call).body());
}
}  // namespace krtu::detail
