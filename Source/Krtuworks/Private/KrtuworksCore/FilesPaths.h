#pragma once

#include <map>
#include <optional>
#include <string>

#include "Api.h"

namespace krtu::detail::filespaths
{
/// `/v1/apps/<slug>/files`.
std::string files(const Resolved& opts);
/// A slot's path.
std::string slot(const Resolved& opts, const std::string& slot);
/// The device's description added to a request's query.
void addDevice(QueryFields& query, const std::optional<std::map<std::string, std::string>>& info);
}  // namespace krtu::detail::filespaths
