#include "FilesLane.h"

#include <algorithm>

namespace krtu::detail
{
Error FilesLane::replaced()
{
    return Error("save_replaced", "A newer save of this slot took the place of this one before it was sent.", 409);
}

FileVersion FilesLane::pump(const PendingUpload& target, const FilesTell& tell)
{
    auto lock = uploads_.lockLane(target);
    const auto lane = uploads_.lane(target);
    const auto at = std::find_if(lane.begin(), lane.end(), [&target](const PendingUpload& u) { return u.uploadId == target.uploadId; });
    if (at == lane.end()) return settledElsewhere(target);
    // The earlier ones never sent go first: this save replaces them whatever became of the others.
    std::vector<PendingUpload> sentEarlier;
    for (auto earlier = lane.begin(); earlier != at; ++earlier)
    {
        if (uploads_.sentAt(*earlier)) sentEarlier.push_back(*earlier);
        else
        {
            uploads_.forget(earlier->uploadId);
            tell(*earlier, "replaced", std::nullopt);
        }
    }
    for (const auto& earlier : sentEarlier)
    {
        const auto ended = settleEarlier(earlier);
        tell(earlier, ended.first, ended.second);
    }
    if (at + 1 != lane.end() && !uploads_.sentAt(target))
    {
        uploads_.forget(target.uploadId);
        throw replaced();
    }
    return sender_.send(target);
}

std::pair<std::string, std::optional<std::string>> FilesLane::settleEarlier(const PendingUpload& upload)
{
    Json state;
    try
    {
        state = sender_.askState(upload);
    }
    catch (const Error& err)
    {
        if (err.code() != "upload_not_found") throw;
        if (upload.conditional || nowMs() - uploads_.sentAt(upload).value_or(0) >= arrivalWindowMs)
        {
            // It never arrived and no longer can (or, with a version check, would be refused if it did): the newer save takes its place.
            uploads_.forget(upload.uploadId);
            return {"replaced", std::nullopt};
        }
        // It may still be on its way: sent again with its id, the server takes both as one upload.
        try
        {
            sender_.send(upload);
            return {"saved", std::nullopt};
        }
        catch (const Error& sent)
        {
            if (!sent.waitsForLater() && sent.code() != "upload_pending") return {"refused", sent.code()};
            throw;
        }
    }
    const auto status = state.getString("status");
    if (status == std::optional<std::string>("ACTIVATED"))
    {
        sender_.activated(upload);
        return {"saved", std::nullopt};
    }
    if (status == std::optional<std::string>("REJECTED"))
    {
        uploads_.forget(upload.uploadId);
        return {"refused", state.getString("code").value_or("write_failed")};
    }
    throw Error("upload_pending", "An earlier save of this slot is still being written; this one goes after it.", 202, std::nullopt, Json::object({{"uploadId", upload.uploadId}}));
}

FileVersion FilesLane::settledElsewhere(const PendingUpload& upload)
{
    Json state;
    try
    {
        state = sender_.askState(upload);
    }
    catch (const Error& err)
    {
        if (err.code() == "upload_not_found") throw replaced();
        throw;
    }
    return sender_.settle(upload, std::move(state));
}
}  // namespace krtu::detail
