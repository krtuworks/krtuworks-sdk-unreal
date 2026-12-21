#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "Api.h"
#include "Events.h"

namespace krtu::detail
{
/// One launch's marker, kept on the device and written again every few seconds while the launch lives.
struct CrashLaunch
{
    std::string id;
    std::string owner;
    std::string build;
    std::optional<std::string> sessionId;
    std::int64_t startedAt = 0;
    std::int64_t beatAt = 0;
    /// In front of the player at the last beat (an app in the background may be closed by the system).
    bool foreground = true;
    /// When the game last told the SDK the device ran low on memory: a launch that ends within a minute of it ended out of memory.
    std::optional<std::int64_t> lowMemoryAt;
    std::optional<int> usedMb;
    std::optional<int> availableMb;

    Json toJson() const;
    static std::optional<CrashLaunch> fromJson(const Json& json);
};

/// How earlier launches ended.
struct CrashJudgement
{
    std::vector<CrashLaunch> dead;
    /// Over, in front of the player, without closing.
    std::vector<CrashLaunch> crashed;
    /// Crashed with a low-memory warning in the minute before their last beat: the only ends the SDK reports itself.
    std::vector<CrashLaunch> oom;
    std::vector<std::int64_t> ends;
    bool crashLoop = false;
};

/// Everything a crash report's body is made of.
struct CrashBodyInput
{
    std::string reportId;
    std::string kind;
    bool handled = false;
    bool fatal = false;
    std::string exceptionType;
    std::string message;
    std::vector<CrashFrame> frames;
    std::string build;
    std::optional<std::string> sessionId;
    std::string occurredAt;
    std::optional<CrashMemory> memory;
    bool statsOn = false;
    std::optional<std::string> level;
    std::optional<EventPosition> position;
    std::vector<Json> breadcrumbs;
    std::string log;
};
}  // namespace krtu::detail
