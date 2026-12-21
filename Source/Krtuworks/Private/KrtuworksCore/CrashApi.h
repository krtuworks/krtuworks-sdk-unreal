#pragma once

#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "ClientConfig.h"
#include "ClientContext.h"
#include "Crashes.h"

namespace krtu::detail
{
/// The crash reports as the app calls them: the report with the moment it was made at, what the crash screen needs to
/// know (is it on, may it send media), and the context of a crash that happens now. No state and no lock of its own.
class CrashApi
{
public:
    CrashApi(CrashReports& crashes, ClientConfig& clientConfig, RemoteConfig& config, SessionKeeper& sessions, Identity& identity, ClientContext& context,
             std::function<bool()> statisticsOn, std::function<std::optional<std::string>()> levelLabel, std::function<void()> scheduleFlush);

    /// A report made inside a call as of `input.context->moment` belongs to that moment's player.
    std::optional<std::string> report(const CrashInput& input);
    std::vector<CrashIssueView> mine();
    std::optional<CrashedLastTime> crashedLastTime() const;
    CrashSetup setup() const;
    /// Read again when the player changed while it was read: every part is then of one player.
    CrashContext context() const;
    void noteMemory(const CrashMemory& memory);
    void addFrame(const std::string& image);

private:
    CrashReports& crashes_;
    ClientConfig& clientConfig_;
    RemoteConfig& config_;
    SessionKeeper& sessions_;
    Identity& identity_;
    ClientContext& context_;
    std::function<bool()> statisticsOn_;
    std::function<std::optional<std::string>()> levelLabel_;
    std::function<void()> scheduleFlush_;
};
}  // namespace krtu::detail
