#pragma once

#include <optional>
#include <string>

#include "FilesUploads.h"

namespace krtu::detail
{
/// The reads of the player's files: the slots and one slot's current version.
class FilesReads
{
public:
    FilesReads(const Resolved& opts, Api& api, FilesUploads& uploads) : opts_(opts), api_(api), uploads_(uploads) {}

    /// The slots of `owner` (default: whoever plays); the call goes only with that player's token.
    SlotList list(const std::optional<std::string>& owner);
    /// A slot's current version; nothing when `ifNoneMatch` (a version id held) is still current.
    std::optional<FileRead> read(const std::string& slot, const std::optional<SaveDevice>& device, const std::optional<std::string>& ifNoneMatch,
                                 const std::optional<std::string>& owner);

private:
    const Resolved& opts_;
    Api& api_;
    FilesUploads& uploads_;
};
}  // namespace krtu::detail
