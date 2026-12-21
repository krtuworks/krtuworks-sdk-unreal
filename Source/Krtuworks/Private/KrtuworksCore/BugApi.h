#pragma once

#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "Bugs.h"
#include "RemoteConfig.h"

namespace krtu::detail
{
/// The player's bug reports as the app calls them: the module gate, the report with the level label, the log, the
/// categories and the player's own list. No state and no lock of its own.
class BugApi
{
public:
    BugApi(RemoteConfig& config, BugReports& bugs, std::function<std::optional<std::string>()> levelLabel, std::function<void()> scheduleFlush);

    static const std::vector<std::string>& categories();
    /// Keeps the report and sends it soon. Throws `module_disabled` when the app turned bug reports off.
    std::string report(const BugReportInput& input);
    std::vector<BugReportView> mine();

private:
    RemoteConfig& config_;
    BugReports& bugs_;
    std::function<std::optional<std::string>()> levelLabel_;
    std::function<void()> scheduleFlush_;
};
}  // namespace krtu::detail
