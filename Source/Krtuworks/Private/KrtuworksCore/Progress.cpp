#include "Progress.h"

namespace krtu::detail
{
ProgressQueue::ProgressQueue(const Resolved& opts, KeyValueStore& store, Api& api, std::function<std::optional<std::string>()> subject)
    : rules_(opts, store), ledger_(opts, store, rules_, subject), sender_(opts, api, ledger_, subject)
{
}

void ProgressQueue::learnKinds(const std::vector<std::pair<std::string, std::string>>& stats)
{
    rules_.learnKinds(stats);
}

void ProgressQueue::learnBoards(const std::vector<std::pair<std::string, BoardRule>>& boards)
{
    rules_.learnBoards(boards);
}

void ProgressQueue::report(const std::string& type, const std::string& key, double value)
{
    ledger_.report(type, key, value);
}

void ProgressQueue::unlock(const std::string& key)
{
    ledger_.unlock(key);
}

void ProgressQueue::submitScore(const std::string& key, std::int64_t value, const std::optional<std::string>& details)
{
    ledger_.submitScore(key, value, details);
}

void ProgressQueue::importScore(const std::string& key, std::int64_t value)
{
    ledger_.importScore(key, value);
}

int ProgressQueue::waiting(const std::string& owner)
{
    return ledger_.waiting(owner);
}

void ProgressQueue::move(const std::string& from, const std::string& to)
{
    ledger_.move(from, to);
}

ProgressFlushResult ProgressQueue::flush()
{
    return sender_.flush();
}

void ProgressQueue::resetBackoff()
{
    sender_.resetBackoff();
}

std::vector<ProgressRefusal> ProgressQueue::refusals() const
{
    return sender_.refusals();
}

void ProgressQueue::drop(const std::string& owner)
{
    ledger_.drop(owner);
}
}  // namespace krtu::detail
