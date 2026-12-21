#include "FilesSend.h"

#include <chrono>

#include "FilesPaths.h"

namespace krtu::detail
{
namespace
{
constexpr auto settlePollLimit = std::chrono::seconds(60);
}  // namespace

Json FilesSend::askState(const PendingUpload& upload)
{
    PlayerCall call;
    call.owner = upload.owner;
    return api_.player(filespaths::slot(opts_, upload.slot) + "/uploads/" + upload.uploadId, call).body();
}

void FilesSend::activated(const PendingUpload& upload)
{
    uploads_.forget(upload.uploadId);
    onSaved_();
}

FileVersion FilesSend::send(const PendingUpload& upload)
{
    PlayerCall call;
    call.method = "PUT";
    call.headers.set("idempotency-key", upload.uploadId);
    call.headers.set("content-type", "application/octet-stream");
    if (upload.conditional)
    {
        if (upload.base) call.headers.set("if-match", *upload.base);
        else call.headers.set("if-none-match", "*");
    }
    call.query = {{"platform", opts_.platform}, {"build", opts_.build}, {"device", upload.device}};
    filespaths::addDevice(call.query, upload.deviceInfo);
    call.body = upload.bytes;
    call.accept = {202};
    call.owner = upload.owner;
    // The sent time is written before the send: a call cut short must still count as possibly arrived.
    const bool sentBefore = uploads_.sentAt(upload).has_value();
    uploads_.markSent(upload, nowMs());
    Answer answer;
    try
    {
        answer = api_.player(filespaths::slot(opts_, upload.slot), call);
    }
    catch (const Error& err)
    {
        // A refusal of the save itself ends it. Anything that can lift (no answer, a busy server, a frozen app, a ban,
        // a merge, a failed refresh) leaves it on the device to be sent again: it is never dropped for them.
        if (!err.waitsForLater()) uploads_.forget(upload.uploadId);
        // A call that never left (the credentials failed first) was not sent at all.
        else if (err.authLayer() && !sentBefore) uploads_.unmarkSent(upload.uploadId);
        throw;
    }
    if (answer.status == 201)
    {
        const auto* file = answer.body().find("file");
        return done(upload, file != nullptr && file->isObject() ? std::optional<FileVersion>(FileVersion::fromJson(*file)) : std::nullopt, std::nullopt);
    }
    return settle(upload, answer.body());
}

FileVersion FilesSend::settle(const PendingUpload& upload, Json state)
{
    const auto started = std::chrono::steady_clock::now();
    const auto generation = generation_();
    std::int64_t wait = 1000;
    while (true)
    {
        const auto status = state.getString("status");
        if (status == std::optional<std::string>("ACTIVATED")) return done(upload, std::nullopt, state["file"].getString("id"));
        if (status == std::optional<std::string>("REJECTED"))
        {
            uploads_.forget(upload.uploadId);
            const auto code = state.getString("code").value_or("write_failed");
            auto details = Json::object({{"upload", state}});
            // An answer replayed from the upload's record does not carry the slot's current version: it is read for the
            // game's choice screen.
            if (code == "file_conflict")
            {
                if (const auto current = currentOf(upload)) details["current"] = *current;
            }
            throw Error(code, "The save was refused.", 409, std::nullopt, details);
        }
        if (std::chrono::steady_clock::now() - started > settlePollLimit)
            throw Error("upload_pending", "The save is still being written; it is finished on a later launch.", 202, std::nullopt, Json::object({{"uploadId", upload.uploadId}}));
        opts_.delay(std::chrono::milliseconds(wait), CancelToken());
        wait = (std::min)(static_cast<std::int64_t>(8000), wait * 2);
        // Another player now: this upload is asked about with its own player's token on a later sign-in.
        if (generation_() != generation) throw Error("context_changed", "The player changed while the save was being written; it is finished when that player signs in again.");
        state = askState(upload);
    }
}

std::optional<Json> FilesSend::currentOf(const PendingUpload& upload)
{
    try
    {
        PlayerCall call;
        call.owner = upload.owner;
        const auto answer = api_.player(filespaths::files(opts_), call);
        for (const auto& slot : answer.body()["slots"].items())
        {
            if (slot.getString("key") == std::optional<std::string>(upload.slot) && slot["file"].isObject()) return slot["file"];
        }
    }
    catch (const Error&)
    {
        // The refusal is told without it.
    }
    return std::nullopt;
}

FileVersion FilesSend::done(const PendingUpload& upload, const std::optional<FileVersion>& file, const std::optional<std::string>& versionId)
{
    activated(upload);
    if (file) return *file;
    // An answer replayed from the upload's record names the version; read the slot for the whole of it.
    const auto slots = reads_.list(upload.owner);
    for (const auto& slot : slots.slots)
    {
        if (slot.key != upload.slot) continue;
        std::vector<FileVersion> versions;
        if (slot.file) versions.push_back(*slot.file);
        versions.insert(versions.end(), slot.devices.begin(), slot.devices.end());
        for (const auto& version : versions)
        {
            if (versionId && version.id == *versionId) return version;
        }
        if (!versions.empty()) return versions.front();
    }
    throw Error("file_not_found", "The saved version is no longer the slot's.", 404);
}
}  // namespace krtu::detail
