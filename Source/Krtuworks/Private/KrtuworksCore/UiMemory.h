#pragma once

#include <optional>
#include <string>

#include "KrtuworksCore/Json.h"

namespace krtu::detail
{
/// A string the UI memory holds: stored as JSON text; a value that is not a JSON string is returned as it is, nothing as empty.
inline std::string rememberedText(const std::optional<std::string>& stored)
{
    if (!stored) return "";
    const auto json = Json::parse(*stored);
    return json && json->isString() ? json->asString() : *stored;
}
}  // namespace krtu::detail
