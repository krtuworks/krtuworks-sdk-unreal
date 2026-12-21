#include "FilesPaths.h"

namespace krtu::detail::filespaths
{
std::string files(const Resolved& opts)
{
    return "/v1/apps/" + urlEncode(opts.slug) + "/files";
}

std::string slot(const Resolved& opts, const std::string& slot)
{
    return files(opts) + "/" + urlEncode(slot);
}

void addDevice(QueryFields& query, const std::optional<std::map<std::string, std::string>>& info)
{
    if (!info) return;
    for (const auto& entry : *info) query.emplace_back(entry.first, entry.second);
}
}  // namespace krtu::detail::filespaths
