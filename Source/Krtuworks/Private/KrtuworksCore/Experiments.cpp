#include "Experiments.h"

namespace krtu::detail
{
Experiments::Experiments(Api& api, RemoteConfig& config, std::function<std::optional<std::string>()> subject) : api_(api), config_(config), subject_(std::move(subject))
{
}

std::vector<Experiment> Experiments::refresh()
{
    const auto asked = subject_();
    const auto answer = api_.player("/v1/me/experiments", PlayerCall());
    std::vector<Experiment> list;
    for (const auto& item : answer.body()["experiments"].items())
    {
        if (item.isObject()) list.push_back(Experiment::fromJson(item));
    }
    // Another player came in while the answer was on its way: their groups are not these.
    if (subject_() != asked) return list;
    std::lock_guard<std::mutex> lock(mutex_);
    values_.clear();
    for (const auto& experiment : list) values_[experiment.configKey] = experiment.value;
    return list;
}

Json Experiments::value(const std::string& key) const
{
    // A/B values count only while the A/B module is on.
    if (config_.moduleOn("abTests"))
    {
        std::lock_guard<std::mutex> lock(mutex_);
        const auto found = values_.find(key);
        if (found != values_.end()) return found->second;
    }
    return config_.get(key);
}

void Experiments::forget()
{
    std::lock_guard<std::mutex> lock(mutex_);
    values_.clear();
}
}  // namespace krtu::detail
