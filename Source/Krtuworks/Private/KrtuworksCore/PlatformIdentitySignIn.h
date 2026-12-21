#pragma once

#include <string>

#include "IdentityState.h"
#include "TokenEndpoint.h"

namespace krtu::detail
{
/// Signs in as the Krtuworks ID the player's game identity (Game Center on iOS, Play Games on Android) is linked to.
/// No state of its own; the epoch is bumped and the tokens written under the identity's named lock.
class PlatformIdentitySignIn
{
public:
    static constexpr const char* platformIdentityGrant = "urn:krtuworks:params:oauth:grant-type:platform-identity";

    PlatformIdentitySignIn(IdentityState& state, TokenEndpoint& endpoint);

    /// `provider` is `GAME_CENTER` or `PLAY_GAMES`, `proof` the signed proof the phone's bridge made (single use at the
    /// server). A guest playing here is not carried (the server never hears of it), so it does not wait for a merge. Throws the server's `invalid_grant`
    /// (`platform_identity_not_linked` when no Krtuworks ID is linked) or `platform_identity_not_configured`.
    Player signIn(const std::string& provider, const Json& proof);

private:
    IdentityState& state_;
    TokenEndpoint& endpoint_;
};
}  // namespace krtu::detail
