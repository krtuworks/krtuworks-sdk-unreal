#include "ClientConfig.h"

namespace krtu::detail
{
ClientConfig::ClientConfig(const Resolved& opts, RemoteConfig& config, Identity& identity, SessionKeeper& sessions, std::function<void(bool)> configRead, std::function<bool()> stopping)
    : opts_(opts), config_(config), identity_(identity), sessions_(sessions), configRead_(std::move(configRead)), stopping_(std::move(stopping))
{
}

bool ClientConfig::refresh()
{
    try
    {
        const auto changed = config_.refresh();
        firstLaunchOffline_.store(false);
        configRead_(config_.moduleOn("announcements"));
        applySessionsSwitch();
        return changed;
    }
    catch (const Error&)
    {
        if (opts_.firstLaunchOnline && !config_.hasCopy() && !identity_.player()) firstLaunchOffline_.store(true);
        throw;
    }
}

void ClientConfig::askOnFirstLaunch()
{
    if (opts_.firstLaunchOnline && !config_.hasCopy()) quietly([this] { refresh(); });
}

bool ClientConfig::gateClosed() const
{
    const auto minVersion = config_.get("minVersion");
    const auto off = config_.switchForBuild();
    return config_.get("maintenance").getBool("enabled") == std::optional<bool>(true) || (minVersion.isString() && RemoteConfig::olderThan(opts_.build, minVersion.asString()))
        || (off && off->mode == "ALL") || (firstLaunchOffline_.load() && !identity_.player());
}

Gate ClientConfig::gate() const
{
    const auto maintenance = config_.get("maintenance");
    const auto minVersion = config_.get("minVersion");
    Gate gate;
    gate.maintenance = maintenance.getBool("enabled") == std::optional<bool>(true);
    gate.maintenanceMessage = maintenance.getString("message");
    gate.updateRequired = minVersion.isString() && RemoteConfig::olderThan(opts_.build, minVersion.asString());
    gate.switchedOff = config_.switchForBuild();
    gate.firstLaunchOffline = firstLaunchOffline_.load() && !identity_.player();
    return gate;
}

std::map<std::string, bool> ClientConfig::moduleStates() const
{
    return config_.moduleStates();
}

bool ClientConfig::sessionsWanted() const
{
    const auto off = config_.switchForBuild();
    return opts_.sessions && config_.moduleOn("sessions") && !(off && off->mode == "ALL");
}

void ClientConfig::applySessionsSwitch()
{
    if (!opts_.sessions || stopping_()) return;
    const bool on = sessionsWanted();
    // A failed open is asked again by the tick once its wait is over.
    if (on && identity_.player() && !sessions_.session() && !sessions_.openFailed()) quietly([this] { sessions_.open(); });
    // Off ends the session, and also an open still on its way and a retry waiting: nothing opens or beats after it.
    else if (!on) sessions_.end();
}

bool ClientConfig::crashesAllowed() const
{
    const auto off = config_.switchForBuild();
    return config_.moduleOn("crashReports") && !(off && off->mode == "ALL");
}
}  // namespace krtu::detail
