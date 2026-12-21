#pragma once

#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "FilesLane.h"
#include "FilesPacing.h"
#include "FilesUploads.h"

namespace krtu::detail
{
/// Saving: a save is written to the store first (it survives the app closing), then sent in its lane's order; a failure that can lift schedules
/// the save for another try, and a SETTINGS save that comes too soon waits for its turn. It keeps no state of its own.
class FilesSaves
{
public:
    FilesSaves(FilesUploads& uploads, FilesPacing& pacing, FilesLane& lane, std::function<std::optional<std::string>()> subject)
        : uploads_(uploads), pacing_(pacing), lane_(lane), subject_(std::move(subject))
    {
    }

    /// Saves a new version of `slot`. Returns the new version once the server activated it; throws `file_conflict` (`details()["current"]`: the
    /// version now in the slot) when another one came first, and `save_replaced` when a newer save of the slot took its place before it was sent.
    FileVersion save(const std::string& slot, const std::string& data, bool conditional, const std::optional<std::string>& baseVersion,
                     const std::optional<SaveDevice>& device, const std::optional<std::string>& owner);
    /// A SETTINGS or DEVICE_SETTINGS save: a slot is written at most once every 30 seconds; one that comes sooner is kept on the device and `queued` is set.
    FileVersion saveSettings(const std::string& slot, const std::string& data, const std::optional<SaveDevice>& device);
    /// pump(), and a failure that can lift schedules the save for another try.
    FileVersion pumpWatched(const PendingUpload& upload, const FilesTell& tell);
    /// Sends the saves whose turn has come; the keys of the slots that were sent. Never throws.
    std::vector<std::string> sendScheduled(bool all);

private:
    /// Writes a save to the store and counts it for the slot's reads.
    PendingUpload enqueue(const std::string& slot, const std::string& data, bool conditional, const std::optional<std::string>& baseVersion,
                          const std::optional<SaveDevice>& device, const std::optional<std::string>& owner);
    void retryLater(const PendingUpload& upload, const Error& err);

    FilesUploads& uploads_;
    FilesPacing& pacing_;
    FilesLane& lane_;
    std::function<std::optional<std::string>()> subject_;
};
}  // namespace krtu::detail
