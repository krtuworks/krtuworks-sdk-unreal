#include "FilesReads.h"

#include <algorithm>

#include "FilesPaths.h"

namespace krtu::detail
{
namespace
{
std::int64_t integerOf(const std::optional<std::string>& text)
{
    if (!text || text->empty()) return 0;
    std::int64_t n = 0;
    for (const char c : *text)
    {
        if (c < '0' || c > '9') return 0;
        n = n * 10 + (c - '0');
    }
    return n;
}
}  // namespace

SlotList FilesReads::list(const std::optional<std::string>& owner)
{
    PlayerCall call;
    call.owner = owner;
    return SlotList::fromJson(api_.player(filespaths::files(opts_), call).body());
}

std::optional<FileRead> FilesReads::read(const std::string& slot, const std::optional<SaveDevice>& device, const std::optional<std::string>& ifNoneMatch,
                                         const std::optional<std::string>& owner)
{
    const auto deviceId = device ? std::optional<std::string>(device->id) : std::nullopt;
    const auto before = uploads_.revision(slot, deviceId);
    PlayerCall call;
    call.query = {{"device", deviceId}, {"platform", opts_.platform}};
    if (device) filespaths::addDevice(call.query, device->info);
    if (ifNoneMatch) call.headers.set("if-none-match", *ifNoneMatch);
    call.accept = {304};
    call.owner = owner;
    const auto answer = api_.player(filespaths::slot(opts_, slot), call);
    if (answer.status == 304) return std::nullopt;
    FileRead result;
    result.bytes = answer.raw.body;
    result.newerLocalSave = uploads_.revision(slot, deviceId) != before;
    result.similarDevice = answer.raw.header("x-krtu-similar-device") == std::optional<std::string>("true");
    if (auto etag = answer.raw.header("etag"))
    {
        if (startsWith(*etag, "W/")) etag = etag->substr(2);
        etag->erase(std::remove(etag->begin(), etag->end(), '"'), etag->end());
        result.versionId = *etag;
    }
    result.generation = integerOf(answer.raw.header("x-krtu-generation"));
    result.sha256 = answer.raw.header("x-krtu-sha256").value_or("");
    result.savedAt = answer.raw.header("x-krtu-saved-at").value_or("");
    return result;
}
}  // namespace krtu::detail
