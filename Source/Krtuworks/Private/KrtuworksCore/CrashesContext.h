#pragma once

#include <functional>
#include <optional>
#include <string>

#include "Api.h"

namespace krtu::detail
{
/// What the crash reports ask of the client: who plays and in what state. Every part reads the moment it needs from here.
struct CrashesContext
{
    /// The owner the device keeps what is made now under (a player's id, or the anonymous owner).
    std::function<std::string()> owner;
    std::function<std::optional<std::string>()> subject;
    std::function<std::optional<std::string>()> sessionId;
    /// The crash module is on and the app allows reports.
    std::function<bool()> allowed;
    /// The player's statistics are on.
    std::function<bool()> statsOn;
    std::function<CrashSettings()> settings;
    std::function<std::optional<std::string>()> level;
    /// Tells the game a fix; false when no one listens (the fix then waits for the next look).
    std::function<bool(const std::string& who, const CrashIssueView&)> fixedTold;
    /// Tells the game an earlier launch's crash found after the start (`CrashedLastTime::late`).
    std::function<void(const CrashedLastTime&)> lateTold;
};
}  // namespace krtu::detail
