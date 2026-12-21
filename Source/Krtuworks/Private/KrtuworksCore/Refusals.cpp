#include "Refusals.h"

#include <algorithm>

#include "EventsIsolation.h"
#include "Infrastructure.h"

namespace krtu::detail
{
Refusals::Refusals(std::size_t most, bool keeps) : most_(most), keeps_(keeps), cap_(most)
{
}

bool Refusals::held(const std::string& id, std::int64_t nowMs) const
{
    std::lock_guard<std::mutex> lock(mutex_);
    const auto found = holds_.find(id);
    return found != holds_.end() && found->second > nowMs;
}

bool Refusals::suspected(const std::string& id) const
{
    std::lock_guard<std::mutex> lock(mutex_);
    return suspects_.count(id) > 0;
}

void Refusals::release()
{
    std::lock_guard<std::mutex> lock(mutex_);
    holds_.clear();
}

void Refusals::forget(const std::vector<std::string>& ids)
{
    std::lock_guard<std::mutex> lock(mutex_);
    for (const auto& id : ids)
    {
        suspects_.erase(id);
        holds_.erase(id);
    }
}

std::size_t Refusals::limit() const
{
    std::lock_guard<std::mutex> lock(mutex_);
    return cap_;
}

void Refusals::served(const std::vector<std::string>& ids)
{
    std::lock_guard<std::mutex> lock(mutex_);
    okAt_ = ++step_;
    streak_ = 0;
    cap_ = (std::min)(most_, cap_ * 2);
    for (const auto& id : ids)
    {
        suspects_.erase(id);
        holds_.erase(id);
    }
}

Refusal Refusals::refused(const std::vector<std::string>& ids)
{
    std::lock_guard<std::mutex> lock(mutex_);
    if (ids.size() > 1)
    {
        if (++streak_ < eventsSplitAfter) return Refusal::Retry;
        streak_ = 0;
        cap_ = (std::max)(static_cast<std::size_t>(1), (ids.size() + 1) / 2);
        return Refusal::Split;
    }
    auto& seen = suspects_[ids.front()];
    if (!keeps_ && seen.fails >= eventsSuspectAfter && okAt_ > seen.at)
    {
        suspects_.erase(ids.front());
        return Refusal::GiveUp;
    }
    const int before = seen.fails;
    ++seen.fails;
    seen.at = ++step_;
    if (keeps_) holds_[ids.front()] = nowMs() + (std::min)(static_cast<std::int64_t>(3600000), static_cast<std::int64_t>(5000) << (std::min)(before, 10));
    return Refusal::Park;
}
}  // namespace krtu::detail
