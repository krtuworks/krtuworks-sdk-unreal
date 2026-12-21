#include "PlayerLifecycle.h"

namespace krtu::detail
{
PlayerLifecycle::PlayerLifecycle(const Parts& parts) : p_(parts)
{
}

void PlayerLifecycle::begin(const std::optional<Player>& player)
{
    owner_ = player ? std::optional<std::string>(player->subject) : std::nullopt;
    // The erasure the note names writes the marks it had not (a refused store); the sweep that follows knows the owners of every mark.
    p_.erasure.finishLeft();
    try
    {
        p_.sweepErased();
    }
    catch (...)
    {
        // The next launch sweeps again.
    }
}

void PlayerLifecycle::forgetPlayer()
{
    p_.licences.forget();
    p_.experiments.forget();
    p_.consent.forget();
    p_.positions.reset();
    p_.mirror.forget();
    p_.studioTokens.forget();
}

void PlayerLifecycle::resetBackoffs()
{
    p_.events.resetBackoff();
    p_.progress.resetBackoff();
    p_.bugs.resetBackoff();
    p_.crashes.resetBackoff();
}

void PlayerLifecycle::onIdentityChanged(const IdentityChange& change)
{
    // A stopped SDK opens nothing again (a late sign-in answer included).
    if (p_.stopping()) return;
    // A merge in progress changes nobody: the game is only told.
    if (change.type == "merging" || change.type == "merging_ended")
    {
        if (change.type == "merging") quietly([this] { p_.mobileAds.playerLeaving(); });
        p_.handlers.tellIdentityChanged(change);
        return;
    }
    if (change.type == "merged" || change.type == "signed_out" || change.type == "deletion_pending" || change.type == "sanctioned")
    {
        p_.sessions.close();
        p_.mobileAds.playerChanged();
        p_.presence.onIdentity(std::nullopt, true);
        forgetPlayer();
        p_.announcements.playerChanged();
        std::lock_guard<std::mutex> lock(ownerMutex_);
        owner_.reset();
    }
    else
    {
        const auto subjectNow = change.player ? std::optional<std::string>(change.player->subject) : std::nullopt;
        {
            std::lock_guard<std::mutex> lock(ownerMutex_);
            // A guest that became a Krtuworks ID is the same player: its session goes on.
            if (owner_ != subjectNow)
            {
                p_.mobileAds.playerChanged();
                p_.sessions.close();
                forgetPlayer();
                p_.announcements.playerChanged();
            }
            owner_ = subjectNow;
        }
        p_.presence.onIdentity(subjectNow, false);
        resetBackoffs();
        p_.settler.post([this] { p_.arrival.settle(); });
        p_.settler.post([this] { quietly([this] { p_.mobileAds.playerSignedIn(); }); });
    }
    p_.handlers.tellIdentityChanged(change);
}

void PlayerLifecycle::dropOwner(const std::string& owner)
{
    // The deletion is told under the identity lock.
    p_.erasure.erase(owner, true);
}

void PlayerLifecycle::signOut()
{
    const auto ticket = p_.identity.beginSignOut();
    quietly(p_.flush);
    quietly([this] { p_.mobileAds.playerLeaving(); });
    std::optional<std::string> current;
    {
        std::lock_guard<std::mutex> lock(ownerMutex_);
        current = owner_;
    }
    // A new sign-in of the same player keeps the session going: only the sign-in the sign-out is for ends it.
    const bool ended = current == ticket.subject && p_.identity.holds(ticket);
    if (ended) p_.sessions.end();
    const bool signedOut = p_.identity.finishSignOut(ticket);
    // The player signed in again in another instance while this one ended the session: it plays on, with a session.
    const auto player = p_.identity.player();
    if (ended && !signedOut && !p_.stopping() && player && player->subject == ticket.subject && !p_.sessions.session() && p_.sessionsWanted())
    {
        quietly([this] { p_.sessions.open(); });
    }
}
}  // namespace krtu::detail
