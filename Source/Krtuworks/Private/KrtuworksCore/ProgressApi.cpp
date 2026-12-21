#include "ProgressApi.h"

namespace krtu::detail
{
ProgressApi::ProgressApi(const Resolved& opts, Api& api, ProgressQueue& progress, PlatformAccount& account, PlatformServices* platform, std::function<void()> scheduleFlush,
                         std::function<void(const std::string&)> remind)
    : opts_(opts), api_(api), progress_(progress), account_(account), platform_(platform), scheduleFlush_(std::move(scheduleFlush)), remind_(std::move(remind))
{
}

ProgressView ProgressApi::read()
{
    PlayerCall call;
    call.query = {{"locale", opts_.locale}};
    const auto answer = api_.player("/v1/me/progress", call);
    auto view = ProgressView::fromJson(answer.body());
    std::vector<std::pair<std::string, std::string>> kinds;
    for (const auto& stat : view.stats) kinds.emplace_back(stat.key, stat.kind);
    progress_.learnKinds(kinds);
    account_.learn(view);
    return view;
}

void ProgressApi::increment(const std::string& key, double by)
{
    progress_.report("add", key, by);
    scheduleFlush_();
}

void ProgressApi::set(const std::string& key, double value)
{
    progress_.report("set", key, value);
    scheduleFlush_();
}

void ProgressApi::submitScore(const std::string& key, std::int64_t value, const std::optional<std::string>& details)
{
    progress_.submitScore(key, value, details);
    scheduleFlush_();
}

void ProgressApi::unlock(const std::string& key)
{
    progress_.unlock(key);
    scheduleFlush_();
    if (platform_ != nullptr && account_.mirroring())
    {
        const auto platformId = account_.achievementId(key);
        if (platformId) quietly([this, &platformId] { platform_->unlockAchievement(*platformId); });
    }
    quietly([this] { remind_("first_achievement"); });
}
}  // namespace krtu::detail
