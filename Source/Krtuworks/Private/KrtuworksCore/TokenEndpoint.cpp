#include "TokenEndpoint.h"

namespace krtu::detail
{
TokenEndpoint::TokenEndpoint(const Resolved& opts, HttpTransport& http, Clock& clock) : opts_(opts), http_(http), clock_(clock)
{
}

Answer TokenEndpoint::post(FormFields fields, const std::string& path, const std::optional<std::string>& clientId) const
{
    fields.emplace_back("client_id", clientId ? *clientId : opts_.clientId);
    return wire::send(http_, clock_, wire::form(opts_.idOrigin + path, fields));
}

StoredTokens TokenEndpoint::tokensFrom(const Answer& answer, const std::string& kind, const std::optional<StoredTokens>& previous, const std::string& via, bool renewal) const
{
    const auto access = answer.body().getString("access_token");
    if (!access || access->empty()) throw Error("invalid_response", "The token answer carries no access token.");
    const auto claims = jwtClaims(*access);
    const auto idToken = answer.body().getString("id_token");
    const auto id = idToken ? std::optional<Json>(jwtClaims(*idToken)) : std::nullopt;
    auto subject = claims.getString("sub");
    if (!subject && id) subject = id->getString("sub");
    if (!subject || subject->empty()) throw Error("invalid_response", "The access token names no player.");
    const bool same = previous && previous->subject == *subject;
    StoredTokens t;
    t.kind = kind;
    t.subject = *subject;
    t.username = id ? id->getString("preferred_username") : std::nullopt;
    if (!t.username && same) t.username = previous->username;
    t.picture = id ? id->getString("picture") : std::nullopt;
    if (!t.picture && same) t.picture = previous->picture;
    t.accessToken = *access;
    const auto exp = claims.getInt("exp");
    t.accessExpiresAt = exp ? *exp * 1000 : clock_.serverNowMs() + 600000;
    t.refreshToken = answer.body().getString("refresh_token");
    if (!t.refreshToken && same) t.refreshToken = previous->refreshToken;
    t.via = via;
    // A refresh keeps the sign-in as it is, also one stored before sign-ins were marked (none).
    t.signIn = renewal && same ? previous->signIn : std::optional<std::string>(uuidV4());
    return t;
}

void TokenEndpoint::checkIdToken(const Answer& answer, const std::string& nonce) const
{
    const auto idToken = answer.body().getString("id_token");
    if (!idToken) throw Error("invalid_response", "The sign-in answer carries no ID token.");
    const auto claims = jwtClaims(*idToken);
    bool audience = false;
    const auto& aud = claims["aud"];
    if (aud.isArray())
    {
        for (const auto& item : aud.items()) audience = audience || (item.isString() && item.asString() == opts_.clientId);
    }
    else
    {
        audience = aud.isString() && aud.asString() == opts_.clientId;
    }
    const auto exp = claims.getInt("exp");
    const bool fresh = exp && *exp * 1000 > clock_.serverNowMs() - 60000;
    if (claims.getString("iss") != opts_.issuer || !audience || claims.getString("nonce") != nonce || !fresh) throw Error("invalid_response", "The ID token is not for this sign-in.");
}
}  // namespace krtu::detail
