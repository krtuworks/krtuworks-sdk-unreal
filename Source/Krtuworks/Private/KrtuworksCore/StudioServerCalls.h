#pragma once

#include <string>

#include "Api.h"
#include "KrtuworksCore/StudioServerTypes.h"
#include "StudioServerTokens.h"

namespace krtu::detail
{
/// The player's calls to the studio's own server: the narrow token of the player the call is for, sent only to the studio's address, and the answer handed
/// back only while that player still plays.
class StudioServerCalls
{
public:
    StudioServerCalls(Api& api, Identity& identity, StudioServerTokens& tokens, HttpTransport& http);

    /// The narrow token of the player who plays now.
    std::string token();
    /// Sends `request` to `url` (https, or http for localhost) with the narrow token of its owner. The studio server's status is the answer, whatever it is; a 401
    /// drops that token (the next call fetches a new one) and the call is not made again, since the studio's call may not be safe to repeat. Throws
    /// `context_changed` (nothing sent) when the owner is not the player of the sign-in the call began in, and (answer dropped) when the player changed while it ran.
    StudioAnswer request(const std::string& url, const StudioRequest& request);

private:
    Api& api_;
    Identity& identity_;
    StudioServerTokens& tokens_;
    HttpTransport& http_;
};
}  // namespace krtu::detail
