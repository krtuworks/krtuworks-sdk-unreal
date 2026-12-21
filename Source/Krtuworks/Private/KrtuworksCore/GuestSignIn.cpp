#include "GuestSignIn.h"

#include <algorithm>
#include <vector>

namespace krtu::detail
{
GuestSignIn::GuestSignIn(const Resolved& opts, HttpTransport& http, Clock& clock, PlatformServices* platform, IdentityState& state, TokenEndpoint& endpoint, SessionEnds& ends)
    : opts_(opts), http_(http), clock_(clock), platform_(platform), state_(state), endpoint_(endpoint), ends_(ends)
{
}

std::string GuestSignIn::challenge(const std::string& purpose)
{
    const auto answer = wire::send(http_, clock_, wire::form(opts_.idOrigin + "/oidc/device-key/challenge", {{"client_id", opts_.clientId}, {"purpose", purpose}}));
    const auto nonce = answer.body().getString("nonce");
    if (answer.status != 200 || !nonce) throw wire::errorOf(answer);
    return *nonce;
}

std::string GuestSignIn::proofWith(const DeviceKey& deviceKey, const std::string& purpose)
{
    const auto nonce = challenge(purpose);
    return deviceKey.signProof(nonce, opts_.clientId, purpose, clock_.serverNowMs() / 1000);
}

std::string GuestSignIn::proof(const std::string& purpose)
{
    const auto deviceKey = state_.loadDeviceKey();
    if (!deviceKey || !deviceKey->known) throw Error("no_guest_key", "This device holds no guest key.");
    return proofWith(*deviceKey, purpose);
}

std::pair<StoredTokens, bool> GuestSignIn::grant(const std::optional<GuestRequest>& request, const std::optional<std::string>& platformTicket)
{
    auto deviceKey = state_.loadDeviceKey();
    if (!deviceKey)
    {
        // Stored before the server hears of it: a lost answer must not leave a guest no key can reach. Another process sharing the store may write its own
        // key at the same time: this one is written, read back, and whatever the store holds now is the key used, before the server is asked for anything.
        const auto made = DeviceKey::create();
        state_.saveDeviceKey(made);
        deviceKey = state_.loadDeviceKey();
        if (!deviceKey) deviceKey = made;
    }
    attempt_ = KeyAttempt{deviceKey->thumbprint, deviceKey->subject, state_.meta().guestRequest, 0};
    // A platform ticket finds the guest of that platform account on a new device and adds this device's key to it, so the
    // grant is tried first and the server asks for the birth date only when the platform account is new.
    if (!deviceKey->known && !request && !platformTicket)
    {
        throw Error("birth_date_required", "A new guest needs the age screen: pass the birth date and the accepted terms.", 400);
    }
    const bool needsAge = !deviceKey->known && !request;
    // The attempt is counted in the key's own record before the server is asked: no guest can open with the key without the count having moved past
    // every refusal shown before it, and a store that cannot take the count stops the attempt here.
    deviceKey->attempts += 1;
    try
    {
        state_.saveDeviceKey(*deviceKey);
    }
    catch (...)
    {
        throw Error("storage_unavailable", "This device could not save the change. Try again.");
    }
    attempt_->number = deviceKey->attempts;
    std::string assertion;
    try
    {
        assertion = proofWith(*deviceKey, "login");
    }
    catch (...)
    {
        // The ticket was never sent: it must not stay valid.
        cancelTicket(platformTicket);
        throw;
    }
    const bool introducing = !deviceKey->known && request.has_value();
    FormFields fields{
        {"grant_type", platformTicket ? opts_.traits().ticket->grantType : std::string(deviceKeyGrant)},
        {"assertion", assertion},
        {"scope", std::string(Resolved::guestScope)},
        {"resource", std::string(Resolved::devResource)},
        {"ticket", platformTicket},
        {"birth_date", introducing ? std::optional<std::string>(request->birthDate) : std::nullopt},
        {"accepted_terms", introducing ? std::optional<std::string>(request->acceptedTerms) : std::nullopt},
    };
    const auto answer = endpoint_.post(fields);
    if (answer.status != 200)
    {
        auto err = wire::errorOf(answer);
        if (err.code() == "terms_required") err.details()["terms"] = orNull(termsIn(err.message()));
        // A ticket may reach a platform account that needs no age answer; a new one does, and the server's refusal means the age screen.
        if (needsAge && err.code() == "invalid_birth_date") throw Error("birth_date_required", "A new guest needs the age screen: pass the birth date and the accepted terms.", 400);
        throw err;
    }
    // A platform ticket of a platform-linked Krtuworks ID signs in as that account (it has a username).
    const auto idToken = answer.body().getString("id_token");
    const auto id = idToken ? std::optional<Json>(jwtClaims(*idToken)) : std::nullopt;
    const std::string kind = platformTicket && id && id->getString("preferred_username") ? "account" : "guest";
    const bool wasKnown = deviceKey->known;
    auto signedIn = endpoint_.tokensFrom(answer, kind, std::nullopt);
    if (!wasKnown || (kind == "guest" && deviceKey->subject != signedIn.subject))
    {
        deviceKey->known = true;
        if (kind == "guest") deviceKey->subject = signedIn.subject;
        state_.saveDeviceKey(*deviceKey);
    }
    // The server says whether this call made the account (a ticket may reach an existing one, a lost answer may be replayed); an answer without the field says no.
    return {signedIn, answer.body().getBool("created") == std::optional<bool>(true)};
}

void GuestSignIn::cancelTicket(const std::optional<std::string>& ticket)
{
    if (ticket && platform_ != nullptr) quietly([this, &ticket] { platform_->cancelWebApiTicket(*ticket); });
}

std::optional<std::string> GuestSignIn::termsIn(const std::string& text)
{
    // `\b[A-Z][A-Z_]*:v\d+\b`, each document once, in order.
    std::vector<std::string> named;
    const auto word = [](char c) { return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_'; };
    for (std::size_t i = 0; i < text.size(); ++i)
    {
        if (!(text[i] >= 'A' && text[i] <= 'Z') || (i > 0 && word(text[i - 1]))) continue;
        std::size_t j = i + 1;
        while (j < text.size() && ((text[j] >= 'A' && text[j] <= 'Z') || text[j] == '_')) ++j;
        if (text.compare(j, 2, ":v") != 0) continue;
        std::size_t k = j + 2;
        while (k < text.size() && text[k] >= '0' && text[k] <= '9') ++k;
        if (k == j + 2 || (k < text.size() && word(text[k]))) continue;
        auto document = text.substr(i, k - i);
        if (std::find(named.begin(), named.end(), document) == named.end()) named.push_back(document);
        i = k - 1;
    }
    if (named.empty()) return std::nullopt;
    std::string joined;
    for (const auto& document : named) joined += (joined.empty() ? "" : " ") + document;
    return joined;
}

StoredTokens GuestSignIn::again(const StoredTokens& stored)
{
    ends_.settleOwedLocked();
    try
    {
        auto signedIn = grant(std::nullopt, std::nullopt).first;
        // The guest signing in again with its key in place of a refresh: the same sign-in goes on.
        if (signedIn.subject == stored.subject) signedIn.signIn = stored.signIn;
        state_.adopt(signedIn);
        return signedIn;
    }
    catch (const Error& e)
    {
        if (e.code() != "invalid_grant" && e.code() != "birth_date_required") throw;
        const auto why = refusalWhy(e);
        if (contains(why, "account_merged")) ends_.mergedLocked(stored.subject, std::nullopt);
        if (contains(why, "account_deleted"))
        {
            ends_.deletedLocked(stored.subject, true, attempt_);
        }
        // A frozen app keeps its grants: the same guest signs in again once it is resumed.
        if (contains(why, "app_suspended")) throw;
        state_.adopt(std::nullopt);
        if (contains(why, "account_deletion_pending")) ends_.deletionPending();
        if (contains(why, "sanctioned")) ends_.sanctioned();
        // A guest without its key has no way back in: the player is told they are signed out, not the grant's own words.
        ends_.endedBy(e.code() == "birth_date_required" ? std::string("signed_out") : why);
    }
}

std::optional<GuestRequest> GuestSignIn::requestFor(const std::optional<std::string>& birthDate, const std::optional<std::string>& acceptedTerms)
{
    // Kept before anything can throw: a sign-in that moved while this waited still leaves the typed answers for the next try.
    auto stored = state_.meta();
    if (birthDate)
    {
        stored.guestRequest = GuestRequest{*birthDate, *acceptedTerms};
        state_.saveMeta(stored);
    }
    else if (acceptedTerms && stored.guestRequest && stored.guestRequest->acceptedTerms != *acceptedTerms)
    {
        stored.guestRequest->acceptedTerms = *acceptedTerms;
        state_.saveMeta(stored);
    }
    return stored.guestRequest;
}

std::pair<StoredTokens, bool> GuestSignIn::grantWithTicket(const std::optional<GuestRequest>& request, const std::optional<std::string>& ticket)
{
    try
    {
        return grant(request, ticket);
    }
    catch (const Error& e)
    {
        if (!ticket || e.code() != opts_.traits().ticket->notConfiguredCode) throw;
    }
    return grant(request, std::nullopt);
}

std::pair<StoredTokens, bool> GuestSignIn::grantOnce(const std::optional<GuestRequest>& request, bool viaTicket)
{
    std::optional<std::string> ticket;
    if (viaTicket)
    {
        ticket = platform_ != nullptr ? platform_->webApiTicket() : std::nullopt;
        if (!ticket) throw Error(opts_.traits().ticket->unavailableCode, opts_.traits().ticket->label + " gave no ticket.");
    }
    try
    {
        return grantWithTicket(request, ticket);
    }
    catch (const Error& e)
    {
        // The server refused the stored answers for good: they are not tried again at every launch.
        if (e.code() == "too_young" || e.code() == "invalid_birth_date")
        {
            auto refused = state_.meta();
            refused.guestRequest.reset();
            state_.saveMeta(refused);
        }
        throw;
    }
}

Error GuestSignIn::keyRefused(const Error& err, const std::optional<KeyAttempt>& refusal)
{
    const auto why = refusalWhy(err);
    if (contains(why, "app_suspended")) return Error("app_suspended", "The app is frozen for now.", 403, err.retryAfter(), err.details());
    if (contains(why, "account_deletion_pending")) return Error("account_deletion_pending", "This account is waiting to be deleted.", 403);
    if (contains(why, "sanctioned")) return Error("sanctioned", "The player is banned from this app.", 403);
    auto details = Json::object({{"description", why}, {"keyThumbprint", Json()}, {"keyAttempt", Json()}});
    if (refusal)
    {
        details["keyThumbprint"] = refusal->thumbprint;
        details["keyAttempt"] = refusal->number;
    }
    return Error("device_key_refused", "This device's guest could not be opened.", 400, std::nullopt, details);
}

void GuestSignIn::retireKeyLocked(const std::string& thumbprint)
{
    ends_.retireKeyLocked(thumbprint);
}

void GuestSignIn::startNewGuest(const std::optional<std::string>& refusedKey, const std::optional<std::int64_t>& refusedAttempt)
{
    auto lock = state_.lockIdentity();
    ends_.settleOwedLocked();
    // The refusal this client remembers is let go only when it dropped the key: a first attempt the store failed, and a choice from a screen that is
    // out of date, leave it, so no later call without a key drops another guest's key.
    std::optional<std::string> about = refusedKey;
    if (!about && refused_) about = refused_->first;
    std::optional<std::int64_t> number = refusedAttempt;
    if (!number && refused_ && about && *about == refused_->first) number = refused_->second;
    const auto kept = state_.loadDeviceKey();
    // The choice is about the refusal the player was shown: another key (or none) means another client already moved on; an attempt made with the key since
    // that refusal (a guest opened here or in another client, a later refusal) leaves it as that guest's way back; an attempt number the call cannot name keeps it.
    if (about && (!kept || kept->thumbprint != *about || !number || kept->attempts != *number)) return;
    // A key that a guest is signed in with now (here or in another client) stays too.
    if (kept)
    {
        const auto signedIn = state_.loadTokens();
        if (signedIn && signedIn->kind == "guest") return;
    }
    // A key kept because its deleted guest's erasure note could not be written goes only once the note is.
    if (!state_.noteIfRetained(kept ? kept->subject : std::nullopt)) throw Error("storage_unavailable", "This device could not save the change. Try again.");
    ends_.dropGuestKeyLocked();
    refused_.reset();
}

Player GuestSignIn::signIn(const std::optional<std::string>& birthDate, const std::optional<std::string>& acceptedTerms, bool viaTicket)
{
    // The terms are the ones the player accepted on the screen the game showed: they are never made up here.
    if (birthDate && (!acceptedTerms || acceptedTerms->empty())) throw Error("birth_date_required", "A birth date comes with the terms the player accepted: pass the accepted terms.", 400);
    // Read before waiting for the lock: a sign-in that starts meanwhile wins over this guest.
    const auto epoch = state_.meta().epoch;
    const auto intent = state_.intents();
    Player made;
    bool created = false;
    {
        auto lock = state_.lockIdentity();
        ends_.settleOwedLocked();
        const auto current = state_.loadTokens();
        if (current)
        {
            state_.adoptFromAnotherInstance(*current);
            return IdentityState::playerOf(*current);
        }
        auto request = requestFor(birthDate, acceptedTerms);
        std::pair<StoredTokens, bool> result;
        for (bool deleted = false;;)
        {
            try
            {
                result = grantOnce(request, viaTicket);
                break;
            }
            catch (const Error& e)
            {
                if (e.code() != "invalid_grant") throw;
                if (!deleted && contains(refusalWhy(e), "account_deleted"))
                {
                    // The guest this device's key belongs to is gone: it starts again from the age screen (or from the answers given with this call).
                    deleted = true;
                    ends_.guestDeletedLocked(attempt_ ? attempt_->subject : std::nullopt, attempt_);
                    if (birthDate) request = GuestRequest{*birthDate, *acceptedTerms};
                    // Kept before the next network step: a transient failure there leaves these answers (and only these) for the retry.
                    ends_.keepRequestLocked(request);
                    continue;
                }
                auto refusal = keyRefused(e, attempt_);
                if (refusal.code() == "device_key_refused" && attempt_) refused_ = std::make_pair(attempt_->thumbprint, attempt_->number);
                throw refusal;
            }
        }
        // Another process on the same store may have started a sign-in meanwhile (the lock is this process's): it wins.
        auto now = state_.meta();
        if (now.epoch != epoch || state_.intents() != intent) throw Error("context_changed", "A sign-in started while the guest was being made; the guest was not used.");
        now.guestRequest.reset();
        state_.saveMeta(now);
        // The tokens are the commit point: what follows is memory only, so the call cannot fail after the session exists and the event is never lost.
        state_.adopt(result.first);
        made = IdentityState::playerOf(result.first);
        created = result.second;
    }
    state_.emit(IdentityChange{made.kind == PlayerKind::Guest ? "guest" : "signed_in", made, false, created, std::nullopt, std::nullopt, std::nullopt});
    return made;
}
}  // namespace krtu::detail
