#pragma once

#include <atomic>
#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "BrowserSignIn.h"
#include "DeviceLinkSignIn.h"
#include "GuestSignIn.h"
#include "IdentityListeners.h"
#include "IdentityModel.h"
#include "IdentityState.h"
#include "PlatformIdentitySignIn.h"
#include "SessionEnds.h"
#include "SignOutFlow.h"
#include "TokenEndpoint.h"
#include "TokenRefresh.h"

namespace krtu::detail
{
/// Who plays: the tokens, the device's guest key, and every way a player arrives or leaves. One token chain
/// per sign-in client; every write of it under one lock, and a refresh writes its answer only over the
/// refresh token it spent. Same rules as the JS SDK (krtuworks-sdk-js/src/identity.ts).
///
/// This class builds the parts and forwards to them; each part owns its own subject (the state and its mutex, the
/// listeners and theirs, the single refresh flight). Lock order across the parts: a refresh flight (`TokenRefresh`)
/// first, then the process-wide named lock `IdentityState::lockName()`, then `IdentityState::stateMutex_`; the listeners'
/// mutex is a leaf taken alone (never held while a listener runs).
class Identity
{
public:
    static constexpr const char* deviceKeyGrant = GuestSignIn::deviceKeyGrant;
    static constexpr const char* platformIdentityGrant = PlatformIdentitySignIn::platformIdentityGrant;
    static constexpr const char* deviceCodeGrant = DeviceLinkSignIn::deviceCodeGrant;
    static constexpr const char* currentTerms = GuestSignIn::currentTerms;

    using Listener = IdentityListeners::Listener;
    using Authenticate = BrowserSignIn::Authenticate;

    Identity(const Resolved& opts, KeyValueStore& store, KeyValueStore& secrets, HttpTransport& http, Clock& clock, PlatformServices* platform);

    /// Listeners hear every change in the order the state changed, never while the identity is locked; on the thread that made it, or
    /// on the one that closes an identity section open meanwhile. They must not wait for the SDK.
    void addListener(Listener listener);
    /// Waits until the listeners heard every change told before this call: the thread that signed a player in may return before they did.
    void waitHeard();
    /// How many changes were told so far: a wait that ends with more told than it began with has more to wait for.
    std::uint64_t toldSoFar();
    /// Runs right before another player (or nobody) takes over, while the earlier one still plays, on the thread
    /// that makes the change and outside the identity's own state lock: the change waits for it.
    /// It is given the leaving player's turn.
    void setChanging(std::function<void(const PlayerTurn& leaving)> changing);

    std::optional<Player> load();
    /// The identity the device keeps of the deleted account `subject` (its tokens and its device key) is gone, or is another player's; false when the store refuses.
    bool release(const std::string& subject, bool lockHeld);
    std::optional<Player> player() const;
    /// Bumped whenever the signed-in player changes; an answer made for another one is dropped.
    int generation() const noexcept { return state_.generation(); }
    /// The player and the generation, read together.
    PlayerTurn turn() const;

    IdentityMeta meta();
    std::vector<std::string> waitingOwners();
    /// The merge of `subject` is settled: it no longer waits, and its guest key (retired by the server) goes.
    void forgetWaitingOwner(const std::string& subject, bool retiredKey = false);

    /// A valid access token, refreshed first when it is about to expire (or `force`). One refresh at a time.
    std::string accessToken(bool force = false);
    /// The access token with the player it belongs to, taken from one copy of the stored tokens under the state
    /// lock: a refresh may hand back another player's tokens (another instance on the same store signed in
    /// meanwhile), and only the pair says whose.
    Credentials credentials(bool force = false);
    /// The server said the player's account went into another one (401 account_merged). Always throws account_merged.
    [[noreturn]] void markMerged(const std::string& previousSubject, const std::optional<std::string>& mergedInto);

    /// The server said the player's account is gone (401 account_deleted): the player signs out (reason
    /// `account_deleted`) and the deleted-account handler drops that owner's queues. Always throws account_deleted.
    [[noreturn]] void markDeleted(const std::string& subject);
    /// Heard when an account is gone, for that owner (the current player or one a queued call was made for).
    void setDeletedHandler(std::function<void(const std::string&)> handler);
    /// The server answered 409 account_merging for the player's call: the game is told once per episode.
    void noteMerging(const std::string& subject);
    /// A call of the player's went through after a merging episode: the game is told once that it ended.
    void noteMergeEnded(const std::string& subject);

    /// The player left a guest the server would not open (`device_key_refused`): the key goes, the next guest is a new one at the age screen.
    void startNewGuest(const std::optional<std::string>& refusedKey = std::nullopt, const std::optional<std::int64_t>& refusedAttempt = std::nullopt);
    /// A proof by this device's guest key for one of the guest's own calls (deletion, data copy).
    std::string guestProof(const std::string& purpose);
    /// Plays as a guest (or, on a platform that gives a ticket, as the platform account's player). A new guest needs the age screen's
    /// answers (13 or older, the current terms); they are kept and tried again on later launches when the
    /// server could not make the guest now. A sign-in the player starts meanwhile wins.
    Player signInAsGuest(const std::optional<std::string>& birthDate, const std::optional<std::string>& acceptedTerms, bool viaTicket);
    /// `terms_required` names the documents in its text: `Accept the current terms: TERMS:v2 PRIVACY:v1.`
    static std::optional<std::string> termsIn(const std::string& text);

    /// The address to send the player to (RFC 8252: the system browser). A guest playing here is carried
    /// along (`krtu_guest`). Starting a sign-in bumps the epoch. When the guest's proof cannot be made (offline,
    /// refused) nothing starts: it throws `guest_carry_failed` (`details.cause` has the reason), so the game can try again
    /// or sign in on purpose with `carryGuest` false.
    std::string beginSignIn(const std::string& redirectUri, bool carryGuest = true);
    /// Finishes a sign-in from the address the browser came back to.
    Player completeSignIn(const std::string& callbackUrl);
    /// The whole desktop sign-in: a loopback listener on 127.0.0.1 (any port, RFC 8252 §7.3), the system
    /// browser opened on the sign-in page, the code exchanged when the browser comes back.
    Player signInWithBrowser(const std::function<void(const std::string&)>& openBrowser, const CancelToken& cancel, bool carryGuest = true);
    /// A phone's return address: the app's own scheme (RFC 8252 §7.1), registered for every app's native client.
    std::string appScheme() const;
    /// The phone sign-in: the platform's authentication session opens the sign-in page and hands back the
    /// address it returned to.
    Player signInWithApp(const Authenticate& authenticate, const CancelToken& cancel, bool carryGuest = true);

    /// Signs in as the Krtuworks ID the player's game identity (Game Center on iOS, Play Games on Android) is linked to:
    /// `provider` is `GAME_CENTER` or `PLAY_GAMES`, `proof` the signed proof the phone's bridge made (single use at the
    /// server). A guest playing here is not carried (the server never hears of it), so it does not wait for a merge. Throws the server's `invalid_grant`
    /// (`platform_identity_not_linked` when no Krtuworks ID is linked) or `platform_identity_not_configured`.
    Player signInWithPlatform(const std::string& provider, const Json& proof);

    DeviceLink startDeviceLink(const std::optional<std::string>& deviceName);
    /// Waits for the player to approve the code on another device (RFC 8628 polling, slow_down respected).
    Player finishDeviceLink(const DeviceLink& link, const CancelToken& cancel);

    /// Forgets the player on this device (a guest's key stays: signing in as the guest again reaches it).
    void signOut();
    /// The first half of a sign-out, before the caller's own work (sending the queue, ending the session):
    /// sign-ins and guests started before it are stopped now, and it names the player it is for.
    SignOutTicket beginSignOut();
    /// The second half: forgets the player the sign-out was started for. A player who signed in while the
    /// caller was busy stays signed in; the old player's token is revoked either way. Says whether it signed out.
    bool finishSignOut(const SignOutTicket& ticket);
    /// The sign-in a sign-out was started for is still the one this instance plays with.
    bool holds(const SignOutTicket& ticket) const;

private:
    // Order matters: each part is built from the ones above it.
    IdentityListeners listeners_;
    IdentityState state_;
    TokenEndpoint endpoint_;
    SessionEnds ends_;
    GuestSignIn guests_;
    TokenRefresh tokens_;
    BrowserSignIn browser_;
    PlatformIdentitySignIn platformSignIn_;
    DeviceLinkSignIn deviceLink_;
    SignOutFlow signOut_;
};
}  // namespace krtu::detail
