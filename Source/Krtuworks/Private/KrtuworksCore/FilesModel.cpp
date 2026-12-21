#include "FilesModel.h"

#include <stdexcept>

#include "KrtuworksCore/Crypto.h"

namespace krtu::detail
{
Json PendingUpload::toJson() const
{
    auto json = Json::object({{"uploadId", uploadId}, {"owner", owner}, {"slot", slot}});
    if (device) json["device"] = *device;
    if (base) json["base"] = *base;
    json["conditional"] = conditional;
    json["sha256"] = sha256;
    json["bytes"] = krtu::base64(bytes);
    if (deviceInfo)
    {
        auto info = Json::object();
        for (const auto& entry : *deviceInfo) info[entry.first] = entry.second;
        json["deviceInfo"] = info;
    }
    json["savedAt"] = savedAt;
    if (seq != 0) json["seq"] = seq;
    if (order) json["order"] = *order;
    if (v2) json["v"] = 2;
    return json;
}

std::optional<PendingUpload> PendingUpload::fromJson(const Json& json)
{
    if (!json.isObject()) return std::nullopt;
    PendingUpload u;
    u.uploadId = json.getString("uploadId").value_or("");
    u.owner = json.getString("owner").value_or("");
    u.slot = json.getString("slot").value_or("");
    u.device = json.getString("device");
    u.base = json.getString("base");
    u.conditional = json.getBool("conditional").value_or(false);
    u.sha256 = json.getString("sha256").value_or("");
    try
    {
        u.bytes = fromBase64(json.getString("bytes").value_or(""));
    }
    catch (const std::invalid_argument&)
    {
        return std::nullopt;
    }
    if (const auto* info = json.find("deviceInfo"); info != nullptr && info->isObject())
    {
        std::map<std::string, std::string> values;
        for (const auto& member : info->members())
        {
            if (member.second.isString()) values[member.first] = member.second.asString();
        }
        u.deviceInfo = values;
    }
    u.savedAt = json.getInt("savedAt").value_or(0);
    u.seq = json.getInt("seq").value_or(0);
    u.order = json.getInt("order");
    u.v2 = json.getInt("v") == std::optional<std::int64_t>(2);
    if (u.uploadId.empty() || u.slot.empty()) return std::nullopt;
    return u;
}
}  // namespace krtu::detail
