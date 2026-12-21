#include "FilesSaves.h"

#include "KrtuworksCore/Crypto.h"

namespace krtu::detail
{
namespace
{
/// The wait after a 429 `too_many_writes` that names no Retry-After (the server allows one write per slot every 10 s).
constexpr std::int64_t writeLimitMs = 10000;
/// The wait after a failure that can lift soon (no answer, a busy server).
constexpr std::int64_t retryAfterFailureMs = 30000;

const FilesTell hearNothing = [](const PendingUpload&, const std::string&, const std::optional<std::string>&) {};
}  // namespace

PendingUpload FilesSaves::enqueue(const std::string& slot, const std::string& data, bool conditional, const std::optional<std::string>& baseVersion,
                                  const std::optional<SaveDevice>& device, const std::optional<std::string>& owner)
{
    const auto playing = subject_();
    if (!playing) throw Error("signed_out", "No player is signed in.");
    if (owner && *owner != *playing) throw Error("context_changed", "The player changed; the save was not made.");
    uploads_.bumpRevision(slot, device ? std::optional<std::string>(device->id) : std::nullopt);
    PendingUpload upload;
    upload.uploadId = uuidV4();
    upload.owner = *playing;
    upload.slot = slot;
    if (device)
    {
        upload.device = device->id;
        upload.deviceInfo = device->info;
    }
    upload.base = baseVersion;
    upload.conditional = conditional;
    upload.sha256 = toHex(sha256(data));
    upload.bytes = data;
    upload.savedAt = nowMs();
    upload.order = uploads_.nextOrder(upload);
    upload.v2 = true;
    uploads_.put(upload);
    return upload;
}

FileVersion FilesSaves::save(const std::string& slot, const std::string& data, bool conditional, const std::optional<std::string>& baseVersion,
                             const std::optional<SaveDevice>& device, const std::optional<std::string>& owner)
{
    const auto upload = enqueue(slot, data, conditional, baseVersion, device, owner);
    return pumpWatched(upload, hearNothing);
}

FileVersion FilesSaves::saveSettings(const std::string& slot, const std::string& data, const std::optional<SaveDevice>& device)
{
    const auto upload = enqueue(slot, data, false, std::nullopt, device, std::nullopt);
    if (pacing_.holdSettings(uploads_.laneName(upload), upload.uploadId))
    {
        FileVersion waiting;
        waiting.slot = slot;
        waiting.device = upload.device;
        waiting.sizeBytes = static_cast<std::int64_t>(data.size());
        waiting.sha256 = upload.sha256;
        waiting.savedAt = isoFromMs(upload.savedAt);
        waiting.queued = true;
        return waiting;
    }
    return pumpWatched(upload, hearNothing);
}

FileVersion FilesSaves::pumpWatched(const PendingUpload& upload, const FilesTell& tell)
{
    try
    {
        return lane_.pump(upload, tell);
    }
    catch (const Error& err)
    {
        retryLater(upload, err);
        throw;
    }
}

void FilesSaves::retryLater(const PendingUpload& upload, const Error& err)
{
    // A merged account's save waits for the player's choice (adoptWaiting or discardWaiting), not for a timer.
    if (err.code() == "account_merged") return;
    if (!err.waitsForLater() && err.code() != "upload_pending") return;
    std::int64_t wait = retryAfterFailureMs;
    if (err.retryAfter()) wait = static_cast<std::int64_t>(*err.retryAfter() * 1000);
    else if (err.status() == 429) wait = writeLimitMs;
    else if (err.waiting()) wait = queueLongWaitMs;
    pacing_.schedule(uploads_.laneName(upload), upload.uploadId, wait, false);
}

std::vector<std::string> FilesSaves::sendScheduled(bool all)
{
    const auto due = pacing_.takeDue(all);
    std::vector<std::string> sent;
    const auto owner = subject_();
    for (const auto& entry : due)
    {
        const auto upload = uploads_.get(entry.second.uploadId);
        // Gone (finished or replaced elsewhere), or its player is away: the player's next arrival finishes it (resume).
        if (!upload || !owner || upload->owner != *owner) continue;
        pacing_.markSent(entry.first);
        try
        {
            pumpWatched(*upload, hearNothing);
            if (!upload->device) sent.push_back(upload->slot);
        }
        catch (const Error&)
        {
            // pumpWatched scheduled it again when it can still go; a refusal for good ended it.
        }
    }
    return sent;
}
}  // namespace krtu::detail
