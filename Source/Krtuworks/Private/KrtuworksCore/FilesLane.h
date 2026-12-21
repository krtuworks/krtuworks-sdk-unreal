#pragma once

#include <string>
#include <utility>
#include <optional>

#include "FilesModel.h"
#include "FilesSend.h"
#include "FilesUploads.h"

namespace krtu::detail
{
/// The saves of one lane (player, slot and device) go one at a time, oldest first, under the lane's named lock (across clients on one store):
/// an earlier save that was never sent is replaced by the newer one; one that was sent is settled first (asked how it ended, or sent again with
/// its id), so an older copy never lands after a newer one. It keeps no state of its own.
class FilesLane
{
public:
    FilesLane(FilesUploads& uploads, FilesSend& sender) : uploads_(uploads), sender_(sender) {}

    /// The error of a save a newer one of its lane took the place of before it was sent.
    static Error replaced();
    /// Sends `target` in its lane's order. `target` itself is replaced when a newer save of the lane waits behind it, unsent. `tell` hears
    /// what became of the earlier ones.
    FileVersion pump(const PendingUpload& target, const FilesTell& tell);

private:
    /// How long after its last send an upload the server does not know can still arrive (an edge holds a whole request before it reaches
    /// the server). Past it, a save no one heard of is gone.
    static constexpr std::int64_t arrivalWindowMs = 15LL * 60LL * 1000LL;

    /// An earlier save of a lane that was sent and whose outcome is not known here: how it ended, before anything newer goes. Throws when
    /// it has not ended yet (or the server cannot be asked): the lane waits.
    std::pair<std::string, std::optional<std::string>> settleEarlier(const PendingUpload& upload);
    /// The save's record is gone: another instance or a resume finished or replaced it; the server says how it ended.
    FileVersion settledElsewhere(const PendingUpload& upload);

    FilesUploads& uploads_;
    FilesSend& sender_;
};
}  // namespace krtu::detail
