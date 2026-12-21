#pragma once

#include <optional>
#include <string>

#include "KrtuworksCore/Export.h"
#include "KrtuworksCore/Json.h"

namespace krtu
{
struct KRTU_API PlayerProfile
{
    Json::Members fields;
    std::optional<std::string> updatedAt;

    static PlayerProfile fromJson(const Json& json);
};
}  // namespace krtu
