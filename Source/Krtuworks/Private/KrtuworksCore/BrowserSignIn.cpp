#include "BrowserSignIn.h"

#include "KrtuworksCore/Crypto.h"
#include "Loopback.h"

namespace krtu::detail
{
namespace
{
constexpr std::int64_t browserPendingTtlMs = 10 * 60000;

std::optional<std::string> browserParam(const std::vector<std::pair<std::string, std::string>>& query, const std::string& name)
{
    for (const auto& entry : query)
    {
        if (entry.first == name) return entry.second;
    }
    return std::nullopt;
}
}  // namespace

BrowserSignIn::BrowserSignIn(const Resolved& opts, KeyValueStore& secrets, IdentityState& state, TokenEndpoint& endpoint, GuestSignIn& guests)
    : opts_(opts), secrets_(secrets), state_(state), endpoint_(endpoint), guests_(guests)
{
}

std::string BrowserSignIn::begin(const std::string& redirectUri, bool carryGuest)
{
    // From here a guest being made in the background is not used: it ends with `context_changed` when it answers.
    state_.startIntent();
    // The epoch this sign-in starts from: a sign-out or another sign-in while the guest's proof is made
    // moves it, and then this one must not start (it would come after the later decision).
    const auto seen = state_.meta().epoch;
    std::optional<std::string> guestProof;
    std::optional<std::string> carried;
    std::optional<std::string> carriedKey;
    const auto playing = state_.player();
    if (playing && playing->kind == PlayerKind::Guest && carryGuest)
    {
        const auto deviceKey = state_.loadDeviceKey();
        // Going on without the guest would leave its progress behind: the sign-in does not start.
        if (!deviceKey || !deviceKey->known)
        {
            throw Error("guest_carry_failed", "The guest could not be carried into the sign-in (it has no key). Try again, or sign in on purpose with carryGuest false.", 0, std::nullopt, Json::object({}));
        }
        // The key's guest is the one carried: a key of another guest than the one this instance plays (another process changed the device) is not a proof for this player.
        if (deviceKey->subject != playing->subject) throw Error("context_changed", "The device keeps the key of another guest than the one playing; this sign-in was not started.");
        const auto carryFailed = [](const std::string& cause, const std::string& message) {
            return Error("guest_carry_failed", "The guest could not be carried into the sign-in (offline or refused). Try again, or sign in on purpose with carryGuest false.", 0, std::nullopt,
                         Json::object({{"cause", cause}, {"causeMessage", message}}));
        };
        try
        {
            guestProof = guests_.proofWith(*deviceKey, "promote");
        }
        catch (const Error& err)
        {
            throw carryFailed(err.code(), err.message());
        }
        catch (const std::exception& err)
        {
            throw carryFailed("exception", err.what());
        }
        catch (...)
        {
            throw carryFailed("exception", "unknown");
        }
        carried = deviceKey->subject;
        carriedKey = deviceKey->thumbprint;
    }
    std::int64_t epoch = 0;
    {
        auto lock = state_.lockIdentity();
        auto current = state_.meta();
        if (current.epoch != seen) throw Error("context_changed", "The player signed out or another sign-in started meanwhile; this one was not started.");
        // A player who arrived while this one waited for the lock was not asked about carrying: the sign-in starts again from the player who plays now.
        const auto nowPlaying = state_.player();
        if ((nowPlaying ? std::optional<std::string>(nowPlaying->subject) : std::nullopt) != (playing ? std::optional<std::string>(playing->subject) : std::nullopt))
        {
            throw Error("context_changed", "Another player arrived meanwhile; this sign-in was not started.");
        }
        // The key that signed the proof is still the device's key, and still the carried guest's.
        if (carriedKey)
        {
            const auto now = state_.loadDeviceKey();
            if (!now || now->thumbprint != *carriedKey) throw Error("context_changed", "The device key changed meanwhile; this sign-in was not started.");
        }
        ++current.epoch;
        state_.saveMeta(current);
        epoch = current.epoch;
    }
    const auto verifier = randomToken(32);
    const auto state = randomToken(16);
    const auto nonce = randomToken(16);
    std::vector<std::pair<std::string, std::string>> query{
        {"client_id", opts_.clientId},
        {"redirect_uri", redirectUri},
        {"response_type", "code"},
        {"scope", Resolved::playerScope},
        // offline_access only counts with prompt=consent (OIDC Core 11); no screen for the app's own players.
        {"prompt", "consent"},
        {"resource", Resolved::devResource},
        {"code_challenge", base64Url(sha256(verifier))},
        {"code_challenge_method", "S256"},
        {"state", state},
        {"nonce", nonce},
    };
    if (guestProof) query.emplace_back("krtu_guest", *guestProof);
    for (const auto& name : secrets_.keys(state_.key("signin:")))
    {
        // A sign-in the player never came back to is of no use after its time.
        const auto json = getJson(secrets_, name);
        const auto old = json ? PendingSignIn::fromJson(*json) : std::nullopt;
        if (!old || nowMs() - old->startedAt > browserPendingTtlMs) secrets_.remove(name);
    }
    putJson(secrets_, state_.key("signin:" + state), PendingSignIn{verifier, nonce, redirectUri, epoch, nowMs(), carried}.toJson());
    std::string url = opts_.idOrigin + "/oidc/auth?";
    for (std::size_t i = 0; i < query.size(); ++i) url += (i == 0 ? "" : "&") + urlEncode(query[i].first) + "=" + urlEncode(query[i].second);
    return url;
}

Player BrowserSignIn::complete(const std::string& callbackUrl)
{
    const auto q = queryOf(callbackUrl);
    const auto state = browserParam(q, "state");
    if (!state) throw Error("invalid_callback", "The address carries no sign-in.");
    const auto pendingJson = getJson(secrets_, state_.key("signin:" + *state));
    secrets_.remove(state_.key("signin:" + *state));
    const auto pending = pendingJson ? PendingSignIn::fromJson(*pendingJson) : std::nullopt;
    if (!pending || nowMs() - pending->startedAt > browserPendingTtlMs) throw Error("invalid_callback", "This sign-in is unknown or too old: start it again.");
    if (const auto error = browserParam(q, "error")) throw Error(*error, browserParam(q, "error_description").value_or("The sign-in did not finish."), 400);
    const auto iss = browserParam(q, "iss");
    if (iss && *iss != opts_.issuer) throw Error("invalid_callback", "The answer came from another issuer.");
    const auto code = browserParam(q, "code");
    if (!code) throw Error("invalid_callback", "The address carries no code.");
    Player made;
    bool promoted = false;
    {
        auto lock = state_.lockIdentity();
        auto current = state_.meta();
        if (current.epoch != pending->epoch) throw Error("context_changed", "Another sign-in started after this one; this one was not used.");
        // The code is exchanged under the lock: a sign-out's revocation of the same player's grant is answered before or after it, never in the middle.
        const auto answer = endpoint_.post({{"grant_type", std::string("authorization_code")},
                                            {"code", code},
                                            {"redirect_uri", pending->redirectUri},
                                            {"code_verifier", pending->verifier},
                                            {"resource", std::string(Resolved::devResource)}});
        if (answer.status != 200) throw wire::errorOf(answer);
        endpoint_.checkIdToken(answer, pending->nonce);
        const auto before = state_.loadTokens();
        const auto next = endpoint_.tokensFrom(answer, "account", before);
        // The guest became this Krtuworks ID: same player, its key retired by the server.
        promoted = before && before->kind == "guest" && before->subject == next.subject;
        std::optional<std::string> retired;
        if (promoted)
        {
            quietly([&] {
                const auto deviceKey = state_.loadDeviceKey();
                if (deviceKey) retired = deviceKey->thumbprint;
            });
        }
        // Signed in to an existing account: the guest that was carried folds into it once the server confirms.
        const auto waiting = IdentityState::noteLeftGuest(current, next, pending->carried);
        // The account's tokens come first (the code is spent, they exist nowhere else): a record the store refuses is owed and written with the next meta save, a key that cannot be removed now is removed later.
        state_.adopt(next);
        state_.saveSignInRecord(current, waiting);
        if (retired) guests_.retireKeyLocked(*retired);
        made = IdentityState::playerOf(next);
    }
    state_.emit(IdentityChange{"signed_in", made, promoted, false, std::nullopt, std::nullopt, std::nullopt});
    return made;
}

Player BrowserSignIn::withBrowser(const std::function<void(const std::string&)>& openBrowser, const CancelToken& cancel, bool carryGuest)
{
    LoopbackReceiver receiver;
    const auto url = begin("http://127.0.0.1:" + std::to_string(receiver.port()) + "/callback", carryGuest);
    openBrowser(url);
    const auto callback = receiver.wait(cancel);
    return complete(callback);
}

std::string BrowserSignIn::appScheme() const
{
    return "com.krtuworks." + opts_.slug;
}

Player BrowserSignIn::withApp(const Authenticate& authenticate, const CancelToken& cancel, bool carryGuest)
{
    const auto scheme = appScheme();
    const auto url = begin(scheme + ":/callback", carryGuest);
    const auto callback = authenticate(url, scheme, cancel);
    return complete(callback);
}
}  // namespace krtu::detail
