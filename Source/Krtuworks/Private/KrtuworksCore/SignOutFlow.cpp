#include "SignOutFlow.h"

namespace krtu::detail
{
SignOutFlow::SignOutFlow(IdentityState& state, TokenEndpoint& endpoint) : state_(state), endpoint_(endpoint)
{
}

SignOutTicket SignOutFlow::begin()
{
    auto lock = state_.lockIdentity();
    auto current = state_.meta();
    ++current.epoch;
    current.guestRequest.reset();
    state_.saveMeta(current);
    const auto stored = state_.loadTokens();
    SignOutTicket ticket;
    if (stored)
    {
        ticket.subject = stored->subject;
        ticket.signIn = stored->signIn;
        ticket.refreshToken = stored->via == "oidc" ? stored->refreshToken : std::nullopt;
    }
    return ticket;
}

bool SignOutFlow::finish(const SignOutTicket& ticket)
{
    // The revocation is sent under the identity lock: it ends the grant of the token, and a sign-in of the same player reuses that grant, so a
    // sign-in must not be able to complete between the check and the answer (the revocation would then end the session it just made).
    auto lock = state_.lockIdentity();
    const auto stored = state_.loadTokens();
    const bool cleared = (stored ? std::optional<std::string>(stored->subject) : std::nullopt) == ticket.subject && (stored ? stored->signIn : std::nullopt) == ticket.signIn;
    std::optional<std::string> refreshToken;
    if (cleared)
    {
        auto current = state_.meta();
        current.signedOutByPlayer = true;
        state_.saveMeta(current);
        state_.adopt(std::nullopt);
        // Told under the lock: a sign-in waiting for it is told after, so a late notice never follows a newer sign-in.
        state_.emit(IdentityChange{"signed_out", std::nullopt, false, false, std::string("signed_out"), std::nullopt, std::nullopt});
        // The same player may have refreshed meanwhile: the token to revoke is the one held now.
        if (stored && stored->via == "oidc") refreshToken = stored->refreshToken;
    }
    // A newer sign-in of the same player lives on the grant this token belongs to: revoking the token would end the new session too.
    else if (!stored || stored->subject != ticket.subject)
    {
        refreshToken = ticket.refreshToken;
    }
    if (refreshToken)
    {
        try
        {
            endpoint_.post({{"token", refreshToken}, {"token_type_hint", std::string("refresh_token")}}, "/oidc/token/revocation");
        }
        catch (const Error&)
        {
            // Offline: the token expires on its own.
        }
    }
    return cleared;
}
}  // namespace krtu::detail
