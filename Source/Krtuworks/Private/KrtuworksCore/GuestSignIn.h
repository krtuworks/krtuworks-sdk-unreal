#pragma once

#include <optional>
#include <string>
#include <utility>

#include "SessionEnds.h"
#include "TokenEndpoint.h"

namespace krtu::detail
{
/// The guest: an account bound to this device's own key, made and signed in again without a screen. A platform that
/// gives a ticket (Steam) finds the guest of the platform account on a new device. No state but the key of its last grant (the key and the
/// age answers live in the identity's state); each sign-in runs under the identity's named lock.
class GuestSignIn
{
public:
    static constexpr const char* deviceKeyGrant = "urn:krtuworks:params:oauth:grant-type:device-key";
    static constexpr const char* currentTerms = contract::terms;

    GuestSignIn(const Resolved& opts, HttpTransport& http, Clock& clock, PlatformServices* platform, IdentityState& state, TokenEndpoint& endpoint, SessionEnds& ends);

    /// Plays as a guest (or, on a platform that gives a ticket, as the platform account's player). A new guest needs the age screen's
    /// answers (13 or older, the current terms); they are kept and tried again on later launches when the
    /// server could not make the guest now. A sign-in the player starts meanwhile wins.
    Player signIn(const std::optional<std::string>& birthDate, const std::optional<std::string>& acceptedTerms, bool viaTicket);
    /// The guest signs in again with its key where a refresh cannot go on; the same sign-in goes on. The tokens stay until the
    /// key has answered: an answer that is not a refusal (offline, busy) or a frozen app is thrown and loses nothing.
    StoredTokens again(const StoredTokens& stored);
    /// The player chose to start again as a new guest after the server refused this device's key (`device_key_refused`): the key and the age answers
    /// are dropped (the old guest stays on the server, and what the device kept for it stays on the device); the next guest starts at the age screen.
    /// The choice is about one refusal: the key the player was shown it for (`refusedKey`, `details()["keyThumbprint"]` of the error) and the attempt number it carried
    /// (`refusedAttempt`, `details()["keyAttempt"]`; for the key this client remembers, else its own). The key goes only while the device still holds that key and no attempt
    /// with it was made after that refusal: a guest opened since (here or in another client), a later refusal, a choice from a screen that is out of date, another key, an attempt
    /// number the call cannot name, or a store that does not answer all keep it. Only a client that never threw a refusal drops whatever key the device holds.
    /// Nothing is dropped while a guest is signed in with the key.
    void startNewGuest(const std::optional<std::string>& refusedKey = std::nullopt, const std::optional<std::int64_t>& refusedAttempt = std::nullopt);
    /// A proof by this device's guest key for one of the guest's own calls (deletion, data copy).
    std::string proof(const std::string& purpose);
    /// A proof by `deviceKey` for `purpose`: the challenge is asked first, the key signs it.
    std::string proofWith(const DeviceKey& deviceKey, const std::string& purpose);
    /// A Steam ticket that was asked for and never sent is cancelled.
    void cancelTicket(const std::optional<std::string>& ticket);
    /// `terms_required` names the documents in its text: `Accept the current terms: TERMS:v2 PRIVACY:v1.`
    static std::optional<std::string> termsIn(const std::string& text);
    /// The guest became a Krtuworks ID: its key is retired (a refusing store leaves it owed, tried again before the next guest operation). Under the identity lock.
    void retireKeyLocked(const std::string& thumbprint);

private:
    std::string challenge(const std::string& purpose);
    std::pair<StoredTokens, bool> grant(const std::optional<GuestRequest>& request, const std::optional<std::string>& platformTicket);
    /// The age answers the sign-in goes on with: what the game just gave, else what an earlier launch kept; the given ones are saved first.
    std::optional<GuestRequest> requestFor(const std::optional<std::string>& birthDate, const std::optional<std::string>& acceptedTerms);
    /// One grant with a platform ticket asked for now (a ticket is used once); the answers the server will give again are not kept.
    std::pair<StoredTokens, bool> grantOnce(const std::optional<GuestRequest>& request, bool viaTicket);
    /// The error the game sees for a key the server refused for a reason that does not end the guest: the player can try again, sign in with a Krtuworks ID or start a new guest.
    static Error keyRefused(const Error& err, const std::optional<KeyAttempt>& refusal);
    /// The grant with the platform's ticket; when the server has no such platform configured, the same grant with the key alone.
    std::pair<StoredTokens, bool> grantWithTicket(const std::optional<GuestRequest>& request, const std::optional<std::string>& ticket);

    const Resolved& opts_;
    HttpTransport& http_;
    Clock& clock_;
    PlatformServices* platform_;
    IdentityState& state_;
    TokenEndpoint& endpoint_;
    SessionEnds& ends_;
    /// The key the last device-key grant went out with; touched under the identity lock only.
    std::optional<KeyAttempt> attempt_;
    /// The key and the attempt number of the last `device_key_refused` this client threw: what a `startNewGuest()` without a key is about; under the identity lock only.
    std::optional<std::pair<std::string, std::int64_t>> refused_;
};
}  // namespace krtu::detail
