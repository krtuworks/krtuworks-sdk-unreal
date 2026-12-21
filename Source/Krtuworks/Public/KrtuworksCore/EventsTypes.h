#pragma once

#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "KrtuworksCore/Export.h"
#include "KrtuworksCore/Json.h"

namespace krtu
{
struct KRTU_API FlushResult
{
    int sent = 0;
    std::vector<std::pair<std::string, std::string>> rejected;
    /// Why the queue stopped early (network_error, switched_off …); nothing when it emptied.
    std::optional<std::string> stoppedBy;
};

/// Where an event happened: a world position (x, y, z in a scene) or a screen position.
struct KRTU_API EventPosition
{
    /// `world` or `screen`.
    std::string space = "world";
    /// The scene or screen name.
    std::string area;
    double x = 0;
    double y = 0;
    std::optional<double> z;

    Json toJson() const;
    static EventPosition fromJson(const Json& json);
};

/// A level, with its world and part when the game has those layers.
struct KRTU_API LevelRef
{
    std::string level;
    std::optional<std::string> world;
    std::optional<std::string> part;
};
}  // namespace krtu
