#pragma once

#include <optional>
#include <string>

#include "FilesReads.h"

namespace krtu::detail
{
/// The platform cloud's copy of a slot put beside the server's, and the choice between them after a merge. It keeps no state of its own.
class FilesOffers
{
public:
    FilesOffers(const Resolved& opts, Api& api, FilesReads& reads) : opts_(opts), api_(api), reads_(reads) {}

    /// Puts the platform cloud's copy `data` in the slot as a version waiting for the player's choice (over the slot's version `current`;
    /// `sessionId` proves the platform account). Returns the waiting version. Not kept in the store: an offer lost is made again on the next
    /// sync, and the server answers `conflict_pending` for one already waiting.
    FileVersion offer(const std::string& slot, const std::string& data, const std::string& current, const std::string& sessionId, const std::optional<std::string>& owner);
    /// After a merge: keep `keep` (the slot's version or the merged one) over `current` (the one the player saw).
    FileVersion resolve(const std::string& slot, const std::string& keep, const std::string& current, const std::optional<std::string>& owner);

private:
    const Resolved& opts_;
    Api& api_;
    FilesReads& reads_;
};
}  // namespace krtu::detail
