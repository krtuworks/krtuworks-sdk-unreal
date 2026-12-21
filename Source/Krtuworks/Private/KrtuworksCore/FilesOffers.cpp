#include "FilesOffers.h"

#include <algorithm>
#include <chrono>

#include "FilesPaths.h"

namespace krtu::detail
{
namespace
{
constexpr auto offerPollLimit = std::chrono::seconds(60);
}  // namespace

FileVersion FilesOffers::offer(const std::string& slot, const std::string& data, const std::string& current, const std::string& sessionId, const std::optional<std::string>& owner)
{
    PlayerCall call;
    call.owner = owner;
    call.method = "PUT";
    call.headers.set("idempotency-key", uuidV4());
    call.headers.set("content-type", "application/octet-stream");
    call.headers.set("if-match", current);
    call.query = {{"platform", opts_.platform}, {"sessionId", sessionId}, {"build", opts_.build}};
    call.body = data;
    call.accept = {202};
    auto state = api_.player(filespaths::slot(opts_, slot) + "/offer", call).body();
    const auto started = std::chrono::steady_clock::now();
    std::int64_t wait = 1000;
    while (state.getString("status") != std::optional<std::string>("ACTIVATED"))
    {
        if (state.getString("status") == std::optional<std::string>("REJECTED"))
            throw Error(state.getString("code").value_or("write_failed"), "The offer was refused.", 409, std::nullopt, Json::object({{"upload", state}}));
        if (std::chrono::steady_clock::now() - started > offerPollLimit)
            throw Error("upload_pending", "The offer is still being written; the next sync looks again.", 202);
        opts_.delay(std::chrono::milliseconds(wait), CancelToken());
        wait = (std::min)(static_cast<std::int64_t>(8000), wait * 2);
        PlayerCall poll;
        poll.owner = owner;
        state = api_.player(filespaths::slot(opts_, slot) + "/uploads/" + state.getString("uploadId").value_or(""), poll).body();
    }
    for (const auto& view : reads_.list(owner).slots)
    {
        if (view.key == slot && view.conflict) return *view.conflict;
    }
    throw Error("file_not_found", "The offered copy is no longer waiting in the slot.", 404);
}

FileVersion FilesOffers::resolve(const std::string& slot, const std::string& keep, const std::string& current, const std::optional<std::string>& owner)
{
    PlayerCall call;
    call.owner = owner;
    call.method = "POST";
    call.json = Json::object({{"keep", keep}, {"current", current}});
    const auto answer = api_.player(filespaths::slot(opts_, slot) + "/resolve", call);
    const auto* file = answer.body().find("file");
    if (file == nullptr || !file->isObject()) throw Error("invalid_response", "The answer names no file.");
    return FileVersion::fromJson(*file);
}
}  // namespace krtu::detail
