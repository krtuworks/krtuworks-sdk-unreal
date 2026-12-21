#pragma once

#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "FilesPacing.h"
#include "FilesSaves.h"
#include "FilesUploads.h"

namespace krtu::detail
{
/// Saves an earlier launch left unfinished (an answer lost, a 202, made offline), and the saves of another player that wait on this device
/// (a merged account's) for the player's choice. It keeps no state of its own.
class FilesResume
{
public:
    FilesResume(FilesUploads& uploads, FilesPacing& pacing, FilesSaves& saves, std::function<std::optional<std::string>()> subject)
        : uploads_(uploads), pacing_(pacing), saves_(saves), subject_(std::move(subject))
    {
    }

    /// Finishes the signed-in player's saves, the newest of each slot (and device) last; an older one never sent is replaced.
    std::vector<ResumedUpload> resume();
    /// Saves of another player waiting on this device: the game asks the player what to keep.
    std::vector<WaitingSave> waitingFor(const std::string& owner);
    /// A save another player left waiting that the player chose to keep: saved now as this player's, over `baseVersion`, with a new upload id.
    FileVersion adoptWaiting(const std::string& uploadId, const std::optional<std::string>& baseVersion);
    /// A waiting save the player chose not to keep.
    void discardWaiting(const std::string& uploadId);
    /// Forgets every save kept for `owner` (the account is gone).
    void dropOwner(const std::string& owner);

private:
    FilesUploads& uploads_;
    FilesPacing& pacing_;
    FilesSaves& saves_;
    std::function<std::optional<std::string>()> subject_;
};
}  // namespace krtu::detail
