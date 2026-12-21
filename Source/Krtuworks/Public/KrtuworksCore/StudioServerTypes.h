#pragma once

#include "KrtuworksCore/Export.h"

#include <optional>
#include <string>

#include "KrtuworksCore/Http.h"
#include "KrtuworksCore/Json.h"

// What a game needs to talk to its own studio server as the player: a call the player's narrow token authorizes, the device's proof and the platform's licence proof.

namespace krtu
{
/// A call to the studio's own server. The URL is an https address (http only for localhost).
struct KRTU_API StudioRequest
{
    std::string method = "GET";
    /// The call's own headers; `authorization` is always the player's narrow token, whatever is set here.
    Headers headers;
    /// A JSON body (sent as application/json). Not together with `body`.
    std::optional<Json> json;
    /// A raw body, with its content type in `headers`.
    std::optional<std::string> body;
    /// The player the call is made for. Default: whoever plays when the call starts. The call goes only with that player's token.
    std::optional<std::string> owner;
    /// How long the call may take; the transport's own limit when not set.
    std::optional<int> timeoutMs;
};

/// The studio server's answer, whatever its status: the game reads it.
struct KRTU_API StudioAnswer
{
    int status = 0;
    Headers headers;
    std::string body;
};

/// The device's proof of a challenge the studio server made: the key the device holds for this app signed it. Krtuworks never sees it.
struct KRTU_API StudioDeviceProof
{
    std::string challenge;
    /// The public key's affine coordinates, base64url (a JWK `EC` `P-256` key).
    std::string x;
    std::string y;
    /// ES256 over `krtuworks-device-proof:` and the challenge, raw r||s, base64url without padding.
    std::string signature;

    /// `{ challenge, publicKey: { kty, crv, x, y }, signature }`, the form the studio server takes.
    Json toJson() const;
};

/// The platform's proof that the player holds the game, for the studio server to pass on.
struct KRTU_API StudioLicenceProof
{
    std::string platform;
    /// The platform's own proof object (Steam: `{ steamTicket }`).
    Json proof;

    /// `{ platform, proof }`.
    Json toJson() const;
};
}  // namespace krtu
