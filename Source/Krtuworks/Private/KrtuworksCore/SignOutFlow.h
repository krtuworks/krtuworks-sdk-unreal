#pragma once

#include "IdentityState.h"
#include "TokenEndpoint.h"

namespace krtu::detail
{
/// The player signs out: in two halves, so the caller can send its queue and end the session between them. The first
/// half (under the identity's named lock) bumps the epoch and names the player the sign-out is for; the second forgets
/// that player only if it still is the one that plays, and revokes the refresh token either way. No state of its own.
class SignOutFlow
{
public:
    SignOutFlow(IdentityState& state, TokenEndpoint& endpoint);

    /// Sign-ins and guests started before it are stopped now, and it names the player it is for.
    SignOutTicket begin();
    /// Forgets the player the sign-out was started for. A player who signed in while the caller was busy stays signed
    /// in; the old player's token is revoked either way. Says whether it signed out.
    bool finish(const SignOutTicket& ticket);

private:
    IdentityState& state_;
    TokenEndpoint& endpoint_;
};
}  // namespace krtu::detail
