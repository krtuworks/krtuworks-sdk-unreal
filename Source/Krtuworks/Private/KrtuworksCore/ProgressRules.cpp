#include "ProgressRules.h"

namespace krtu::detail
{
std::string ProgressRules::kindsKey() const
{
    return "krtu:" + opts_.clientId + ":statKinds";
}

std::string ProgressRules::boardsKey() const
{
    return "krtu:" + opts_.clientId + ":boardRules";
}

std::optional<BoardRule> ProgressRules::ruleOf(const std::string& boardKey) const
{
    std::lock_guard<std::mutex> lock(mutex_);
    const auto found = boards_.find(boardKey);
    if (found == boards_.end()) return std::nullopt;
    return found->second;
}

std::optional<std::string> ProgressRules::kindOf(const std::string& statKey) const
{
    std::lock_guard<std::mutex> lock(mutex_);
    const auto found = kinds_.find(statKey);
    if (found == kinds_.end()) return std::nullopt;
    return found->second;
}

void ProgressRules::loadKinds()
{
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (kindsLoaded_) return;
    }
    const auto json = getJson(store_, kindsKey());
    std::lock_guard<std::mutex> lock(mutex_);
    if (kindsLoaded_) return;
    if (json)
    {
        for (const auto& member : json->members())
        {
            if (member.second.isString()) kinds_[member.first] = member.second.asString();
        }
    }
    kindsLoaded_ = true;
}

void ProgressRules::loadBoards()
{
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (boardsLoaded_) return;
    }
    const auto json = getJson(store_, boardsKey());
    std::lock_guard<std::mutex> lock(mutex_);
    if (boardsLoaded_) return;
    if (json)
    {
        for (const auto& member : json->members())
        {
            const auto sortOrder = member.second.getString("sortOrder");
            const auto uploadMethod = member.second.getString("uploadMethod");
            if (sortOrder && uploadMethod) boards_[member.first] = BoardRule{*sortOrder, *uploadMethod};
        }
    }
    boardsLoaded_ = true;
}

void ProgressRules::learnBoards(const std::vector<std::pair<std::string, BoardRule>>& boards)
{
    loadBoards();
    auto json = Json::object();
    {
        std::lock_guard<std::mutex> lock(mutex_);
        for (const auto& board : boards) boards_[board.first] = board.second;
        for (const auto& board : boards_) json[board.first] = Json::object({{"sortOrder", board.second.sortOrder}, {"uploadMethod", board.second.uploadMethod}});
    }
    putJson(store_, boardsKey(), json);
}

void ProgressRules::learnKinds(const std::vector<std::pair<std::string, std::string>>& stats)
{
    loadKinds();
    auto json = Json::object();
    {
        std::lock_guard<std::mutex> lock(mutex_);
        for (const auto& stat : stats) kinds_[stat.first] = stat.second;
        for (const auto& kind : kinds_) json[kind.first] = kind.second;
    }
    putJson(store_, kindsKey(), json);
}
}  // namespace krtu::detail
