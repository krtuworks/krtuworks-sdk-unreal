#pragma once

#include <optional>
#include <string>
#include <vector>

#include "IdentityState.h"

namespace krtu::detail
{
/// How a player's sign-in ends because the server said so: merged into another account, deleted, banned, waiting
/// to be deleted, or refused for good. Each one stores what must survive, tells the listeners, and throws the error
/// the caller's call ends with. No state and no lock of its own; the `...Locked` ones are called under the identity's
/// named lock, the others take it.
/// The key a device-key grant went out with and the age answers kept at that moment: what a refusal of that grant is about, so the cleanup
/// that follows touches that key and those answers and nothing another guest has put in their place.
struct KeyAttempt
{
    std::string thumbprint;
    std::optional<std::string> subject;
    std::optional<GuestRequest> request;
    /// The attempt number of this grant (the key's count after it was counted).
    std::int64_t number = 0;
};

class SessionEnds
{
public:
    explicit SessionEnds(IdentityState& state);

    static Error signedOut();

    /// 401 `account_merged`: the owner waits for the merge check, and when it still is the stored player it signs out.
    [[noreturn]] void mergedLocked(const std::string& previousSubject, const std::optional<std::string>& mergedInto);
    [[noreturn]] void merged(const std::string& previousSubject, const std::optional<std::string>& mergedInto);

    /// 401 `account_deleted`: the note that the data is to be erased is written first; then the stored player signs out (its stored identity goes; when
    /// the store refused the note the session ends in memory only and the identity stays, so the next launch is told again) and the deleted-account
    /// handler drops that owner's queues. `guestKey`: the device's key goes with it (a guest whose key the server refused as deleted, `attempt` names the key
    /// that grant used), also only after the note.
    [[noreturn]] void deletedLocked(const std::string& subject, bool guestKey, const std::optional<KeyAttempt>& attempt);
    [[noreturn]] void deleted(const std::string& subject);

    /// The guest became a Krtuworks ID: its key (`thumbprint`) is retired. A store that refuses leaves the removal owed (`settleOwedLocked`). Under the identity lock; never throws.
    void retireKeyLocked(const std::string& thumbprint);
    /// The device's key and the age answers go (throws when the store refuses).
    void dropGuestKeyLocked();
    /// What a deleted account's cleanup left undone because the store refused it is done again; never throws. Called under the identity lock before
    /// the next guest operation.
    void settleOwedLocked();
    /// The server said this device's guest is deleted (the device-key grant was refused with `account_deleted`) and nobody is signed in as it: the note
    /// that its data is to be erased is written first, then the device's key and the age answers go (when the store refused the note the key stays, so
    /// the next launch is told again); the game hears `signed_out` (`account_deleted`) naming `subject` and everything the device kept for that player
    /// goes. A store that refuses part of the cleanup keeps none of it for the player: the rest stays owed (`settleOwedLocked`). Under the identity lock; the
    /// caller goes on (a new guest starts at the age screen). Does not throw for the store.
    void guestDeletedLocked(const std::optional<std::string>& subject, const std::optional<KeyAttempt>& attempt);
    /// Keeps the age answers the new guest is made with (the ones given with the call, else the ones kept for it): they belong to the new guest, so
    /// the cleanup still owed for a deleted one no longer names them. Throws when the store refuses.
    void keepRequestLocked(const std::optional<GuestRequest>& request);

    /// The player is already out; the listeners hear why and the call ends.
    [[noreturn]] void sanctioned();
    [[noreturn]] void deletionPending();
    [[noreturn]] void endedBy(const std::optional<std::string>& why);

    /// The player is out for want of a refresh token (an account's access token expired).
    [[noreturn]] void expired();
    /// Another instance on the same store signed the player out meanwhile: this one hears it too.
    [[noreturn]] void signedOutElsewhere();

private:
    struct Owed
    {
        std::optional<std::string> subject;
        bool guestKey;
        std::optional<KeyAttempt> attempt;
    };

    /// The cleanup of a deleted account: its key and age answers (`guestKey`) and its place among the owners waiting for a merge check. What the store
    /// refuses stays owed. The key goes only while the store still holds the key of `attempt`, the answers only while they are the ones kept then and no
    /// other guest's key stands.
    void cleanDeletedLocked(const Owed& owed);
    void clearRequestLocked(const std::optional<GuestRequest>& kept);

    IdentityState& state_;
    /// Cleanups the store refused; touched under the identity lock only.
    std::vector<Owed> owed_;
};
}  // namespace krtu::detail
