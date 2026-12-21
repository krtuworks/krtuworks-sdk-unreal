#pragma once

#include <optional>
#include <string>

#include "IdentityModel.h"

namespace krtu::detail
{
/// The server's token endpoint and what comes back from it: no state of its own, no lock.
class TokenEndpoint
{
public:
    TokenEndpoint(const Resolved& opts, HttpTransport& http, Clock& clock);

    /// A form post to the endpoint (`path`, the client's own `client_id` unless `clientId` names another).
    Answer post(FormFields fields, const std::string& path = "/oidc/token", const std::optional<std::string>& clientId = std::nullopt) const;
    /// The tokens an answer carries. A refresh (`renewal`) of the same player keeps the sign-in's mark, a new sign-in gets a new one.
    StoredTokens tokensFrom(const Answer& answer, const std::string& kind, const std::optional<StoredTokens>& previous, const std::string& via = "oidc", bool renewal = false) const;
    /// OIDC Core 3.1.3.7 for a token straight from the token endpoint over TLS: issuer, audience, nonce, time.
    void checkIdToken(const Answer& answer, const std::string& nonce) const;

private:
    const Resolved& opts_;
    HttpTransport& http_;
    Clock& clock_;
};
}  // namespace krtu::detail
