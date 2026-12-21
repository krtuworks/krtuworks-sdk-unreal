#include "CrashApi.h"

namespace krtu::detail
{
CrashApi::CrashApi(CrashReports& crashes, ClientConfig& clientConfig, RemoteConfig& config, SessionKeeper& sessions, Identity& identity, ClientContext& context,
                   std::function<bool()> statisticsOn, std::function<std::optional<std::string>()> levelLabel, std::function<void()> scheduleFlush)
    : crashes_(crashes),
      clientConfig_(clientConfig),
      config_(config),
      sessions_(sessions),
      identity_(identity),
      context_(context),
      statisticsOn_(std::move(statisticsOn)),
      levelLabel_(std::move(levelLabel)),
      scheduleFlush_(std::move(scheduleFlush))
{
}

std::optional<std::string> CrashApi::report(const CrashInput& input)
{
    std::optional<std::string> reportId;
    if (input.context)
    {
        const MomentScope scope(input.context->moment);
        reportId = crashes_.report(input);
    }
    else
    {
        reportId = crashes_.report(input);
    }
    if (reportId) scheduleFlush_();
    return reportId;
}

std::vector<CrashIssueView> CrashApi::mine()
{
    return crashes_.mine();
}

std::optional<CrashedLastTime> CrashApi::crashedLastTime() const
{
    return crashes_.crashedLastTime();
}

CrashSetup CrashApi::setup() const
{
    CrashSetup setup;
    setup.enabled = clientConfig_.crashesAllowed();
    setup.statistics = statisticsOn_();
    setup.settings = config_.crashSettings();
    setup.media = setup.enabled && setup.statistics && setup.settings.media;
    if (const auto session = sessions_.session()) setup.sessionId = session->id;
    return setup;
}

CrashContext CrashApi::context() const
{
    for (int attempt = 0; attempt < 3; ++attempt)
    {
        const auto before = identity_.turn();
        CrashContext made;
        made.moment = context_.moment();
        // The statistics choice in memory is the player's who plays now: a moment of another player has none.
        made.statistics = made.moment.subject == before.subject && statisticsOn_();
        if (const auto session = sessions_.session()) made.sessionId = session->id;
        made.level = levelLabel_();
        const auto after = identity_.turn();
        if (after.subject == before.subject && after.generation == before.generation) return made;
    }
    CrashContext unsure;
    unsure.moment = context_.moment();
    return unsure;
}

void CrashApi::noteMemory(const CrashMemory& memory)
{
    crashes_.noteMemory(memory);
}

void CrashApi::addFrame(const std::string& image)
{
    crashes_.addFrame(image);
}
}  // namespace krtu::detail
