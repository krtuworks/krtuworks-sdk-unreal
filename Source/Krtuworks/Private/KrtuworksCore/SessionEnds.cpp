#include "SessionEnds.h"

#include <algorithm>

namespace krtu::detail
{
SessionEnds::SessionEnds(IdentityState& state) : state_(state)
{
}

Error SessionEnds::signedOut()
{
    return Error("signed_out", "No player is signed in.");
}

void SessionEnds::mergedLocked(const std::string& previousSubject, const std::optional<std::string>& mergedInto)
{
    auto current = state_.meta();
    IdentityState::addWaiting(current, previousSubject);
    // The server's word ends the player here whatever the store says; a refused record of the owner is written with the next meta save.
    try
    {
        state_.saveMeta(current);
    }
    catch (...)
    {
        state_.oweOwner(previousSubject);
    }
    // A late answer for a player who already left must not sign out the one who plays now.
    const auto stored = state_.loadTokens();
    if (stored && stored->subject == previousSubject)
    {
        state_.adopt(std::nullopt);
        state_.emit(IdentityChange{"merged", std::nullopt, false, false, std::nullopt, previousSubject, mergedInto});
    }
    throw Error("account_merged", "This account was merged into another one; sign in with it.", 401, std::nullopt, Json::object({{"mergedInto", orNull(mergedInto)}}));
}

void SessionEnds::merged(const std::string& previousSubject, const std::optional<std::string>& mergedInto)
{
    auto lock = state_.lockIdentity();
    mergedLocked(previousSubject, mergedInto);
}

void SessionEnds::deletedLocked(const std::string& subject, bool guestKey, const std::optional<KeyAttempt>& attempt)
{
    const auto stored = state_.loadTokens();
    const auto held = state_.player();
    // The note that the data is to be erased comes before anything of the identity leaves: a store that refuses it keeps the identity and the key.
    const bool noted = state_.noteDeleted(subject);
    const bool storedIsIt = stored && stored->subject == subject;
    // Another process moved the store on while this instance still plays the deleted player: it ends here too, follows the store and tells the game.
    const bool onlyHeldIsIt = !storedIsIt && held && held->subject == subject;
    if (storedIsIt || onlyHeldIsIt)
    {
        if (storedIsIt && noted) state_.adopt(std::nullopt, EndedSession{subject, stored->signIn});
        else state_.endInMemory();
        if (state_.firstTellOfDeleted(subject))
        {
            IdentityChange change;
            change.type = "signed_out";
            change.reason = "account_deleted";
            change.previousSubject = subject;
            state_.emit(change);
        }
        if (onlyHeldIsIt && stored) state_.adoptFromAnotherInstance(*stored);
    }
    // A deleted guest's account is gone with its key: the device makes a new guest the next time.
    if (noted) cleanDeletedLocked(Owed{subject, guestKey, attempt});
    state_.tellDeleted(subject);
    throw Error("account_deleted", "This account was deleted.", 401);
}

void SessionEnds::clearRequestLocked(const std::optional<GuestRequest>& kept)
{
    auto current = state_.meta();
    if (!current.guestRequest || !kept || !(*current.guestRequest == *kept)) return;
    current.guestRequest.reset();
    state_.saveMeta(current);
}

void SessionEnds::dropGuestKeyLocked()
{
    state_.removeDeviceKey();
    auto current = state_.meta();
    if (!current.guestRequest) return;
    current.guestRequest.reset();
    state_.saveMeta(current);
}

void SessionEnds::cleanDeletedLocked(const Owed& owed)
{
    bool done = true;
    if (owed.guestKey && owed.attempt)
    {
        bool another = false;
        try
        {
            const auto key = state_.loadDeviceKey();
            if (key && key->thumbprint == owed.attempt->thumbprint) state_.removeDeviceKey();
            else another = key.has_value();
        }
        catch (...)
        {
            done = false;
        }
        try
        {
            if (!another) clearRequestLocked(owed.attempt->request);
        }
        catch (...)
        {
            done = false;
        }
    }
    if (owed.subject)
    {
        // Whatever the device still stores of the deleted account's player (a stored identity a failed removal left) goes with it, and only that.
        if (!state_.release(*owed.subject, true)) done = false;
        try
        {
            state_.forgetOwnerLocked(*owed.subject);
        }
        catch (...)
        {
            done = false;
        }
    }
    const auto same = [&](const Owed& other) { return other.subject == owed.subject && other.guestKey == owed.guestKey; };
    owed_.erase(std::remove_if(owed_.begin(), owed_.end(), same), owed_.end());
    if (!done) owed_.push_back(owed);
}

void SessionEnds::retireKeyLocked(const std::string& thumbprint)
{
    settleOwedLocked();
    cleanDeletedLocked(Owed{std::nullopt, true, KeyAttempt{thumbprint, std::nullopt, std::nullopt}});
}

void SessionEnds::settleOwedLocked()
{
    const auto pending = owed_;
    for (const auto& owed : pending) cleanDeletedLocked(owed);
}

void SessionEnds::guestDeletedLocked(const std::optional<std::string>& subject, const std::optional<KeyAttempt>& attempt)
{
    const bool noted = !subject || state_.noteDeleted(*subject);
    if (noted) cleanDeletedLocked(Owed{subject, true, attempt});
    // A key that never learned its guest's subject is told once by the key: the game hears the guest is gone, with no subject to erase.
    if (!state_.firstTellOfDeleted(subject ? *subject : "key:" + (attempt ? attempt->thumbprint : std::string()))) return;
    IdentityChange change;
    change.type = "signed_out";
    change.reason = "account_deleted";
    change.previousSubject = subject;
    state_.emit(change);
    if (subject) state_.tellDeleted(*subject);
}

void SessionEnds::keepRequestLocked(const std::optional<GuestRequest>& request)
{
    auto current = state_.meta();
    current.guestRequest = request;
    state_.saveMeta(current);
    for (auto& owed : owed_)
    {
        if (owed.attempt) owed.attempt->request.reset();
    }
}

void SessionEnds::deleted(const std::string& subject)
{
    auto lock = state_.lockIdentity();
    deletedLocked(subject, false, std::nullopt);
}

void SessionEnds::sanctioned()
{
    state_.emit(IdentityChange{"sanctioned", std::nullopt, false, false, std::nullopt, std::nullopt, std::nullopt});
    throw Error("sanctioned", "The player is banned from this app.", 403);
}

void SessionEnds::deletionPending()
{
    state_.emit(IdentityChange{"deletion_pending", std::nullopt, false, false, std::nullopt, std::nullopt, std::nullopt});
    throw Error("account_deletion_pending", "This account is waiting to be deleted.", 403);
}

void SessionEnds::endedBy(const std::optional<std::string>& why)
{
    state_.emit(IdentityChange{"signed_out", std::nullopt, false, false, why, std::nullopt, std::nullopt});
    throw signedOut();
}

void SessionEnds::expired()
{
    state_.adopt(std::nullopt);
    IdentityChange change;
    change.type = "signed_out";
    change.reason = "expired";
    state_.emit(change);
    throw signedOut();
}

void SessionEnds::signedOutElsewhere()
{
    const auto had = state_.player();
    state_.adopt(std::nullopt);
    if (had)
    {
        IdentityChange change;
        change.type = "signed_out";
        change.reason = "signed_out";
        state_.emit(change);
    }
    throw signedOut();
}
}  // namespace krtu::detail
