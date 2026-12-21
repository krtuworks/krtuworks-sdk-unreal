#pragma once

#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "Api.h"
#include "OwnerData.h"
#include "FilesLane.h"
#include "FilesModel.h"
#include "FilesOffers.h"
#include "FilesPacing.h"
#include "FilesReads.h"
#include "FilesResume.h"
#include "FilesSaves.h"
#include "FilesSend.h"
#include "FilesUploads.h"

namespace krtu::detail
{
/// The player's files in the app's slots, the rules of krtuworks-sdk-js/src/files.ts: a save is written to the store first, sent with its
/// upload id as the Idempotency-Key and asked about until it is final; a conflict comes back with the slot's current version for the game's
/// choice screen.
///
/// This class builds the parts, wires them and passes the calls on. State: FilesUploads keeps the revisions' mutex and the save order (an
/// atomic), FilesPacing the schedule's mutex; both are leaves (nothing is called while one is held). The only other lock is the lane's named
/// lock (`FilesUploads::laneName`, across clients on one store): FilesLane::pump holds it while it sends, asks and settles, and nothing named
/// is taken inside it; the pacing mutex is never held while it is held.
class Files : public OwnerData
{
public:
    /// A save made before anybody signed in does not exist (a save needs a player), and the saves a merged account left waiting stay where they
    /// are: the merge settlement hands them to the game, which chooses what happens to each.
    void adoptAnonymous(const std::string&) override {}
    void merged(const std::string&, const std::string&) override {}
    void deleted(const std::string& owner) override { dropOwner(owner); }

    Files(const Resolved& opts, Api& api, KeyValueStore& store, std::function<std::optional<std::string>()> subject, std::function<int()> generation, std::function<bool(const std::string&)> erased,
          std::function<void()> onSaved);

    /// The slots of `owner` (default: whoever plays); the call goes only with that player's token.
    SlotList list(const std::optional<std::string>& owner = std::nullopt);
    /// A slot's current version; nothing when `ifNoneMatch` (a version id held) is still current. `owner`: the player the read is for
    /// (default: whoever plays); another player's token is never used.
    std::optional<FileRead> read(const std::string& slot, const std::optional<SaveDevice>& device, const std::optional<std::string>& ifNoneMatch,
                                 const std::optional<std::string>& owner = std::nullopt);
    /// Saves a new version of `slot`. Returns the new version once the server activated it; throws `file_conflict` (`details()["current"]`: the
    /// version now in the slot) when another one came first, and `save_replaced` when a newer save of the slot took its place before it was sent.
    /// `conditional`: whether `baseVersion` is meant (none = the slot must be empty); SETTINGS-like slots need neither.
    /// `owner`: the player the save is for; `context_changed` when another one plays (default: whoever plays).
    FileVersion save(const std::string& slot, const std::string& data, bool conditional, const std::optional<std::string>& baseVersion, const std::optional<SaveDevice>& device,
                     const std::optional<std::string>& owner = std::nullopt);
    /// A SETTINGS or DEVICE_SETTINGS save: a slot is written at most once every 30 seconds. The first save goes at once; one that comes sooner is
    /// kept on the device (the newest content of the slot wins) and sent when its turn comes (sendScheduled), at the latest when the app pauses or
    /// ends. The answer of such a save is not a version yet: `queued` is set and `id` is empty.
    FileVersion saveSettings(const std::string& slot, const std::string& data, const std::optional<SaveDevice>& device);
    /// Sends the saves whose turn has come (a settings save that waited, a save a 429 or a waiting refusal held back); with `all`, every settings
    /// save that waits for its turn goes now too (a retry keeps the server's wait). Returns the keys of the slots that were sent. Never throws: a
    /// send that fails again is scheduled once more.
    std::vector<std::string> sendScheduled(bool all);
    /// Whether a scheduled save is due now.
    bool scheduledDue();
    /// Forgets every save kept for `owner` (the account is gone).
    void dropOwner(const std::string& owner);
    /// Saves left unfinished by an earlier launch (an answer lost, a 202, made offline): finishes the signed-in player's, the newest of each slot
    /// (and device) last; an older one never sent is replaced.
    std::vector<ResumedUpload> resume();
    /// Saves of another player waiting on this device (a merged account's): the game asks the player what to keep.
    std::vector<WaitingSave> waitingFor(const std::string& owner);
    /// A save another player left waiting (a merged account's) that the player chose to keep: saved now as this player's, over `baseVersion`
    /// (the slot's version the player saw), with a new upload id.
    FileVersion adoptWaiting(const std::string& uploadId, const std::optional<std::string>& baseVersion);
    /// A waiting save the player chose not to keep.
    void discardWaiting(const std::string& uploadId);
    /// Puts the platform cloud's copy `data` in the slot as a version waiting for the player's choice (over the slot's version `current`;
    /// `sessionId` proves the platform account). Returns the waiting version.
    FileVersion offer(const std::string& slot, const std::string& data, const std::string& current, const std::string& sessionId, const std::optional<std::string>& owner = std::nullopt);
    /// After a merge: keep `keep` (the slot's version or the merged one) over `current` (the one the player saw).
    FileVersion resolve(const std::string& slot, const std::string& keep, const std::string& current, const std::optional<std::string>& owner = std::nullopt);

private:
    FilesUploads uploads_;
    FilesPacing pacing_;
    FilesReads reads_;
    FilesSend sender_;
    FilesLane lane_;
    FilesSaves saves_;
    FilesResume resume_;
    FilesOffers offers_;
};
}  // namespace krtu::detail
