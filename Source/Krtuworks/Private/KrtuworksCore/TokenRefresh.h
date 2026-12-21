#pragma once

#include <functional>
#include <string>

#include "SessionEnds.h"
#include "TokenEndpoint.h"

namespace krtu::detail
{
/// A valid access token for the player who plays, refreshed first when it is about to expire (or when forced), one
/// refresh at a time (`refreshing_`, whose own mutex is a leaf). A refresh runs under the identity's named lock, so
/// two instances on one store never spend one refresh token twice: the order is `refreshing_` run, then the named lock,
/// then the state's own mutex. A refresh writes its answer only over the refresh token it spent.
class TokenRefresh
{
public:
    /// `guestAgain` signs a guest in again with its key when its refresh cannot go on.
    TokenRefresh(const Resolved& opts, Clock& clock, IdentityState& state, TokenEndpoint& endpoint, SessionEnds& ends, std::function<StoredTokens(const StoredTokens&)> guestAgain);

    std::string accessToken(bool force = false);
    /// The access token with the player it belongs to, taken from one copy of the stored tokens under the state's lock: a
    /// refresh may hand back another player's tokens (another instance on the same store signed in meanwhile), and
    /// only the pair says whose.
    Credentials credentials(bool force = false);

private:
    StoredTokens refresh(const std::string& usedAccess);
    StoredTokens refused(const StoredTokens& stored, const Error& err);

    const Resolved& opts_;
    Clock& clock_;
    IdentityState& state_;
    TokenEndpoint& endpoint_;
    SessionEnds& ends_;
    std::function<StoredTokens(const StoredTokens&)> guestAgain_;
    SingleFlight<StoredTokens> refreshing_;
};
}  // namespace krtu::detail
