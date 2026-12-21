#pragma once

#include <map>
#include <optional>
#include <string>
#include <vector>

#include "KrtuworksCore/Export.h"
#include "KrtuworksCore/Json.h"

namespace krtu
{
struct KRTU_API StatView
{
    std::string key;
    std::string name;
    std::optional<std::string> description;
    /// SUM, MAX, MIN or LATEST.
    std::string kind;
    std::string valueType;
    std::optional<double> value;
    std::optional<std::string> updatedAt;
    /// The stat's id on each platform (STEAM: the stat's API name).
    std::map<std::string, std::string> platformIds;

    static StatView fromJson(const Json& json);
};

struct KRTU_API AchievementView
{
    std::string key;
    std::string id;
    std::optional<std::string> name;
    std::optional<std::string> description;
    bool hidden = false;
    bool retired = false;
    bool unlocked = false;
    std::optional<std::string> unlockedAt;
    std::map<std::string, std::string> platformIds;
    std::optional<std::string> iconUrl;
    std::optional<std::string> lockedIconUrl;

    static AchievementView fromJson(const Json& json);
};

struct KRTU_API ProgressView
{
    std::optional<std::string> locale;
    std::vector<StatView> stats;
    std::vector<AchievementView> achievements;

    static ProgressView fromJson(const Json& json);
};

/// A stat, achievement or score op the server refused for good (it left the queue).
struct KRTU_API ProgressRefusal
{
    /// `stat`, `unlock` or `score`.
    std::string type;
    std::string key;
    std::string code;
};

struct KRTU_API ProgressFlushResult
{
    int applied = 0;
    std::optional<std::string> stoppedBy;
    /// The stats' values after the ops the server applied.
    std::map<std::string, double> values;
};

struct KRTU_API PlatformSyncResult
{
    std::vector<std::string> unlockedHere;
    std::vector<std::string> toPlatform;
    /// Platform ids support took back here; cleared on the platform too.
    std::vector<std::string> toClear;
    /// Keys of the stats the server took in from the platform's values.
    std::vector<std::string> statsImported;
    /// Platform ids of the stats the server named and the platform was set to (stored at once).
    std::vector<std::string> statsToPlatform;
};
}  // namespace krtu
