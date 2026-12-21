#pragma once

#include <functional>
#include <string>

#include "GuestSignIn.h"

namespace krtu::detail
{
/// Sign-in with Krtuworks ID in the system browser: authorization code + PKCE (RFC 8252). What a sign-in that was
/// started keeps (verifier, nonce, return address, epoch) lives in the secret store under `signin:<state>` for ten
/// minutes; the epoch lives in the meta record, bumped under the identity's named lock. No in-memory state.
class BrowserSignIn
{
public:
    using Authenticate = std::function<std::string(const std::string& url, const std::string& scheme, const CancelToken& cancel)>;

    BrowserSignIn(const Resolved& opts, KeyValueStore& secrets, IdentityState& state, TokenEndpoint& endpoint, GuestSignIn& guests);

    /// The address to send the player to. A guest playing here is carried along (`krtu_guest`). Starting a sign-in
    /// bumps the epoch. When the guest's proof cannot be made nothing starts: it throws `guest_carry_failed`.
    std::string begin(const std::string& redirectUri, bool carryGuest);
    /// Finishes a sign-in from the address the browser came back to.
    Player complete(const std::string& callbackUrl);
    /// The whole desktop sign-in: a loopback listener on 127.0.0.1 (any port, RFC 8252 section 7.3), the system
    /// browser opened on the sign-in page, the code exchanged when the browser comes back.
    Player withBrowser(const std::function<void(const std::string&)>& openBrowser, const CancelToken& cancel, bool carryGuest);
    /// A phone's return address: the app's own scheme (RFC 8252 section 7.1).
    std::string appScheme() const;
    Player withApp(const Authenticate& authenticate, const CancelToken& cancel, bool carryGuest);

private:
    const Resolved& opts_;
    KeyValueStore& secrets_;
    IdentityState& state_;
    TokenEndpoint& endpoint_;
    GuestSignIn& guests_;
};
}  // namespace krtu::detail
