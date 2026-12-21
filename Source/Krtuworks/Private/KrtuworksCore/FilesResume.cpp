#include "FilesResume.h"

#include <algorithm>

namespace krtu::detail
{
std::vector<ResumedUpload> FilesResume::resume()
{
    std::vector<ResumedUpload> output;
    const auto owner = subject_();
    if (!owner) return output;
    std::vector<std::pair<std::string, PendingUpload>> newest;
    for (const auto& id : uploads_.idsWithoutOrphans())
    {
        const auto upload = uploads_.get(id);
        if (!upload || upload->owner != *owner) continue;
        const auto lane = uploads_.laneName(*upload);
        const auto held = std::find_if(newest.begin(), newest.end(), [&lane](const auto& entry) { return entry.first == lane; });
        if (held == newest.end()) newest.emplace_back(lane, *upload);
        else if (FilesUploads::before(held->second, *upload)) held->second = *upload;
    }
    const FilesTell tell = [&output](const PendingUpload& u, const std::string& outcome, const std::optional<std::string>& code) {
        output.push_back(ResumedUpload{u.uploadId, u.slot, outcome, code});
    };
    for (const auto& entry : newest)
    {
        const auto& upload = entry.second;
        try
        {
            // Sent again with the same id and bytes: the server answers what the first one did.
            saves_.pumpWatched(upload, tell);
            tell(upload, "saved", std::nullopt);
        }
        catch (const Error& err)
        {
            const auto outcome = err.code() == "save_replaced" ? "replaced" : err.code() == "upload_pending" || err.waitsForLater() ? "waiting" : "refused";
            tell(upload, outcome, err.code());
        }
    }
    return output;
}

std::vector<WaitingSave> FilesResume::waitingFor(const std::string& owner)
{
    std::vector<WaitingSave> output;
    for (const auto& upload : uploads_.all())
        if (upload.owner == owner) output.push_back(WaitingSave{upload.uploadId, upload.slot, upload.savedAt});
    return output;
}

FileVersion FilesResume::adoptWaiting(const std::string& uploadId, const std::optional<std::string>& baseVersion)
{
    const auto waiting = uploads_.get(uploadId);
    if (!waiting) throw Error("upload_not_found", "No such waiting save on this device.", 404);
    std::optional<SaveDevice> device;
    if (waiting->device) device = SaveDevice{*waiting->device, waiting->deviceInfo.value_or(std::map<std::string, std::string>())};
    auto saved = saves_.save(waiting->slot, waiting->bytes, true, baseVersion, device, std::nullopt);
    uploads_.forget(uploadId);
    return saved;
}

void FilesResume::discardWaiting(const std::string& uploadId)
{
    uploads_.forget(uploadId);
}

void FilesResume::dropOwner(const std::string& owner)
{
    pacing_.forget(uploads_.forgetOwner(owner));
}
}  // namespace krtu::detail
