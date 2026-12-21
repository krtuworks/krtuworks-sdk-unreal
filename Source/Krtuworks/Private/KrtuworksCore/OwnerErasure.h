#pragma once

#include <functional>
#include <memory>
#include <optional>
#include <mutex>
#include <string>
#include <vector>

#include "ErasureNote.h"
#include "KrtuworksCore/Store.h"
#include "OwnerData.h"

namespace krtu::detail
{
/// Erases what the device keeps for an account that is deleted, and keeps going until it is all gone. A durable note "owner X is to be erased" is
/// written first (the identity of the deleted account leaves the device only after it, see `IdentityState::noteDeleted`); each part is erased on its
/// own (a part that fails does not stop the others); the stored identity of the account is the last part and goes only once the note is durable; the
/// note goes only when every part is done, that identity included, and the permanent mark for the other clients is in the store, and the next launch finishes what the note still
/// names. A note the store refuses is written again once the parts have been tried. The note names a subject, so a new sign-in of the same person (a
/// new subject) is another player and is never touched.
///
/// `eraseMutex_` serializes the notes and parts of one client's erasures (an erasure takes parts' own locks inside it); the note's own read-modify-write
/// takes the named lock of the note, which is a leaf. The identity lock is never taken under `eraseMutex_` (the deletion is told under the identity lock and then
/// waits for `eraseMutex_`).
class OwnerErasure
{
public:
    /// `playing` is the subject who plays now: the data of a player who plays is never erased. `releaseIdentity` removes what the device keeps of the
    /// deleted account's own identity (tokens, device key): the last part of the erasure; false when the store refuses.
    /// `scope` is who shares the store (the note is changed under the lock of every such process); `fence(subject)` waits for what is being written for the
    /// subject and drops what is written afterwards (`ErasedOwners::fence`); true when the permanent mark for the other clients is in the store.
    OwnerErasure(KeyValueStore& store, const std::string& clientId, std::shared_ptr<ProcessScope> scope, std::function<bool(const std::string&)> fence,
                 const std::vector<OwnerData*>& owners, std::function<std::optional<std::string>()> playing,
                 std::function<bool(const std::string&, bool identityLockHeld)> releaseIdentity);

    /// The account of `subject` is gone: nothing of it stays on this device. Never throws; what cannot be erased now stays on the note.
    /// `identityLockHeld` when the caller holds the identity lock (the player's deletion is told under it): removing the stored identity then does not take it again.
    void erase(const std::string& subject, bool identityLockHeld = false);
    /// A launch finishes what an earlier one left: every subject the note names, except the one who plays now (its data stays, and so does the note: it goes only when the data is gone).
    void finishLeft();

private:
    ErasureNote note_;
    const std::vector<OwnerData*>& owners_;
    std::function<std::optional<std::string>()> playing_;
    std::function<bool(const std::string&, bool identityLockHeld)> releaseIdentity_;
    std::function<bool(const std::string&)> fence_;
    /// Erases every part for `subject`, each on its own; true when some part could not be erased. The caller holds `eraseMutex_`.
    bool erasePartsLocked(const std::string& subject);

    std::mutex eraseMutex_;
};
}  // namespace krtu::detail
