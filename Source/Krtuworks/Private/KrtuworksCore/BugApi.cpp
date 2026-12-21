#include "BugApi.h"

namespace krtu::detail
{
BugApi::BugApi(RemoteConfig& config, BugReports& bugs, std::function<std::optional<std::string>()> levelLabel, std::function<void()> scheduleFlush)
    : config_(config), bugs_(bugs), levelLabel_(std::move(levelLabel)), scheduleFlush_(std::move(scheduleFlush))
{
}

const std::vector<std::string>& BugApi::categories()
{
    return BugReports::categories();
}

std::string BugApi::report(const BugReportInput& input)
{
    if (!config_.moduleOn("bugReports")) throw Error("module_disabled", "Bug reports are off in this app.", 403);
    auto reportId = bugs_.report(input, levelLabel_());
    scheduleFlush_();
    return reportId;
}

std::vector<BugReportView> BugApi::mine()
{
    return bugs_.mine();
}
}  // namespace krtu::detail
