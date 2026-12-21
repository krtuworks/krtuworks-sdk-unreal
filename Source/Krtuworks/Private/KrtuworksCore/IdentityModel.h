#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "ContractData.h"
#include "Infrastructure.h"

namespace krtu::detail
{
struct StoredTokens
{
    std::string kind = "guest";
    std::string subject;
    std::optional<std::string> username;
    std::optional<std::string> picture;
    std::string accessToken;
    /// Milliseconds on the server's clock.
    std::int64_t accessExpiresAt = 0;
    std::optional<std::string> refreshToken;
    /// `oidc` (the token endpoint) or `device` (a console: refreshed through the device broker).
    std::string via = "oidc";
    /// Marks one sign-in: a refresh keeps it, a new sign-in (also of the same player) gets a new one. Absent in tokens stored before it existed.
    std::optional<std::string> signIn;

    Json toJson() const;
    static std::optional<StoredTokens> fromJson(const Json& json);
};

/// Whom a sign-out is for, taken when it starts: the player then, and that player's refresh token (kept only when it is revoked at the token endpoint).
struct SignOutTicket
{
    std::optional<std::string> subject;
    std::optional<std::string> signIn;
    std::optional<std::string> refreshToken;
};

struct GuestRequest
{
    std::string birthDate;
    std::string acceptedTerms;

    bool operator==(const GuestRequest& other) const { return birthDate == other.birthDate && acceptedTerms == other.acceptedTerms; }
};

/// The session a sign-out or a deletion is for: only a stored record of it goes (a record of this subject, and of this sign-in when it is named).
struct EndedSession
{
    std::optional<std::string> subject;
    std::optional<std::string> signIn;
};

struct IdentityMeta
{
    std::int64_t epoch = 0;
    std::vector<std::string> waitingOwners;
    std::optional<GuestRequest> guestRequest;
    /// The player signed out on purpose: the launch does not sign them back in with the phone's game identity. Set only by the
    /// explicit sign-out (never by an expired or revoked sign-in, a deleted or merged account); cleared by any successful interactive sign-in.
    bool signedOutByPlayer = false;

    Json toJson() const;
    static IdentityMeta fromJson(const Json& json);
};

struct PendingSignIn
{
    std::string verifier;
    std::string nonce;
    std::string redirectUri;
    std::int64_t epoch = 0;
    std::int64_t startedAt = 0;
    /// The subject of the guest whose proof this sign-in carried (`krtu_guest`); none when no guest was carried.
    std::optional<std::string> carried;

    Json toJson() const;
    static std::optional<PendingSignIn> fromJson(const Json& json);
};

/// The device's own key: a P-256 pair made here and kept in the platform's secret store
///. A guest's account is bound to it; it never leaves the device. `known` once the
/// server has taken it; `subject` the guest it signs in.
struct DeviceKey
{
    std::string d;
    std::string x;
    std::string y;
    std::string thumbprint;
    bool known = false;
    std::optional<std::string> subject;
    /// The attempts made with this key to open a guest (a request to the server with it): a refusal names the count it was told at, so a choice about it can
    /// tell a later attempt. Zero for a key stored before attempts were counted.
    std::int64_t attempts = 0;

    static DeviceKey create();
    /// RFC 7638: the required members only, in lexicographic order, no whitespace.
    static std::string thumbprintOf(const std::string& x, const std::string& y);
    /// The compact JWS a device-key call carries: header `{ alg: ES256, typ: krtu-device-key+jwt, jwk }`,
    /// claims `{ nonce, client_id, purpose, key_thumbprint, iat }`. `iat` is the server's clock as far as it
    /// is known: a device whose clock is off still signs inside the server's minute.
    std::string signProof(const std::string& nonce, const std::string& clientId, const std::string& purpose, std::int64_t iat) const;

    Json toJson() const;
    static std::optional<DeviceKey> fromJson(const Json& json);
};

/// An access token together with the player it belongs to, read from the same stored tokens.
struct Credentials
{
    std::string accessToken;
    std::string subject;
};

/// A JWT's claims, unverified: the SDK reads its own tokens, the servers judge them.
Json jwtClaims(const std::string& token);

/// The query of a return address, read from the text (a phone's return has the app's own scheme).
std::vector<std::pair<std::string, std::string>> queryOf(const std::string& url);

/// Whether a return address belongs to the sign-in opened at `openedUrl`: not when it carries another
/// sign-in's `state` (a late return of an earlier sign-in on the same scheme).
bool returnBelongsTo(const std::string& openedUrl, const std::string& returnedUrl);

/// The server's description of a refused grant (its `error_description`), or the error's message.
std::string refusalWhy(const Error& err);
}  // namespace krtu::detail
