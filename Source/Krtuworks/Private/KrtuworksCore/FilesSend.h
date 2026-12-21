#pragma once

#include <functional>
#include <optional>
#include <string>

#include "FilesReads.h"
#include "FilesUploads.h"

namespace krtu::detail
{
/// Sends one save with its upload id as the Idempotency-Key and asks about it until it is final; a conflict comes back with the slot's current
/// version for the game's choice screen. It keeps no state of its own: what is kept lives in `FilesUploads`.
class FilesSend
{
public:
    FilesSend(const Resolved& opts, Api& api, FilesUploads& uploads, FilesReads& reads, std::function<int()> generation, std::function<void()> onSaved)
        : opts_(opts), api_(api), uploads_(uploads), reads_(reads), generation_(std::move(generation)), onSaved_(std::move(onSaved))
    {
    }

    /// Sends `upload`: a version when the server activated it, throws the server's refusal, `upload_pending` while it is still being written.
    FileVersion send(const PendingUpload& upload);
    /// Follows an upload that is being written (`state`) until it ended.
    FileVersion settle(const PendingUpload& upload, Json state);
    /// How the server says an upload ended (it asks); `upload_not_found` when it does not know it.
    Json askState(const PendingUpload& upload);
    /// An earlier upload that the server activated: kept no more, the app is told a save was made.
    void activated(const PendingUpload& upload);

private:
    /// The slot's current version as the server's JSON, for a refusal that has to name it.
    std::optional<Json> currentOf(const PendingUpload& upload);
    FileVersion done(const PendingUpload& upload, const std::optional<FileVersion>& file, const std::optional<std::string>& versionId);

    const Resolved& opts_;
    Api& api_;
    FilesUploads& uploads_;
    FilesReads& reads_;
    std::function<int()> generation_;
    std::function<void()> onSaved_;
};
}  // namespace krtu::detail
