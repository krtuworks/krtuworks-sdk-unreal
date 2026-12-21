#pragma once

#include <optional>
#include <string>

#include "KrtuworksCore/Export.h"
#include "KrtuworksCore/Json.h"

namespace krtu
{
/// The owner's switch for a build: `TELEMETRY` stops the statistics, `ALL` stops every call (the game shows the message).
struct KRTU_API BuildSwitch
{
    std::string build;
    std::string mode;
    std::string message;
};

struct KRTU_API Gate
{
    bool maintenance = false;
    std::optional<std::string> maintenanceMessage;
    /// The owner's minimum version is newer than this build: the player must update from the store.
    bool updateRequired = false;
    std::optional<BuildSwitch> switchedOff;
    /// `firstLaunch` is `online` in krtuworks-config.json and the very first launch cannot reach the server: the game
    /// shows "connect to play" and tries again (Client::refreshConfig). Cleared by the first answer of the server.
    bool firstLaunchOffline = false;
};

struct KRTU_API Experiment
{
    std::string key;
    std::string configKey;
    std::string group;
    Json value;

    static Experiment fromJson(const Json& json);
};
}  // namespace krtu
