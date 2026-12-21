#include "Identity.h"

namespace krtu::detail
{
Identity::Identity(const Resolved& opts, KeyValueStore& store, KeyValueStore& secrets, HttpTransport& http, Clock& clock, PlatformServices* platform)
    : state_(opts, store, secrets, listeners_),
      endpoint_(opts, http, clock),
      ends_(state_),
      guests_(opts, http, clock, platform, state_, endpoint_, ends_),
      tokens_(opts, clock, state_, endpoint_, ends_, [this](const StoredTokens& stored) { return guests_.again(stored); }),
      browser_(opts, secrets, state_, endpoint_, guests_),
      platformSignIn_(state_, endpoint_),
      deviceLink_(opts, state_, endpoint_),
      signOut_(state_, endpoint_)
{
}

void Identity::addListener(Listener listener)
{
    listeners_.add(std::move(listener));
}

void Identity::waitHeard()
{
    state_.waitHeard();
}

std::uint64_t Identity::toldSoFar()
{
    return state_.toldSoFar();
}

void Identity::setChanging(std::function<void(const PlayerTurn&)> changing)
{
    listeners_.setChanging(std::move(changing));
}

void Identity::setDeletedHandler(std::function<void(const std::string&)> handler)
{
    listeners_.setDeletedHandler(std::move(handler));
}

std::optional<Player> Identity::load()
{
    return state_.load();
}

bool Identity::release(const std::string& subject, bool lockHeld)
{
    return state_.release(subject, lockHeld);
}

std::optional<Player> Identity::player() const
{
    return state_.player();
}

PlayerTurn Identity::turn() const
{
    return state_.turn();
}

IdentityMeta Identity::meta()
{
    return state_.meta();
}

std::vector<std::string> Identity::waitingOwners()
{
    return state_.waitingOwners();
}

void Identity::forgetWaitingOwner(const std::string& subject, bool retiredKey)
{
    state_.forgetWaitingOwner(subject, retiredKey);
}

std::string Identity::accessToken(bool force)
{
    return tokens_.accessToken(force);
}

Credentials Identity::credentials(bool force)
{
    return tokens_.credentials(force);
}

void Identity::markMerged(const std::string& previousSubject, const std::optional<std::string>& mergedInto)
{
    ends_.merged(previousSubject, mergedInto);
}

void Identity::markDeleted(const std::string& subject)
{
    ends_.deleted(subject);
}

void Identity::noteMerging(const std::string& subject)
{
    state_.noteMerging(subject);
}

void Identity::noteMergeEnded(const std::string& subject)
{
    state_.noteMergeEnded(subject);
}

void Identity::startNewGuest(const std::optional<std::string>& refusedKey, const std::optional<std::int64_t>& refusedAttempt)
{
    guests_.startNewGuest(refusedKey, refusedAttempt);
}

std::string Identity::guestProof(const std::string& purpose)
{
    return guests_.proof(purpose);
}

Player Identity::signInAsGuest(const std::optional<std::string>& birthDate, const std::optional<std::string>& acceptedTerms, bool viaTicket)
{
    return guests_.signIn(birthDate, acceptedTerms, viaTicket);
}

std::optional<std::string> Identity::termsIn(const std::string& text)
{
    return GuestSignIn::termsIn(text);
}

std::string Identity::beginSignIn(const std::string& redirectUri, bool carryGuest)
{
    return browser_.begin(redirectUri, carryGuest);
}

Player Identity::completeSignIn(const std::string& callbackUrl)
{
    return browser_.complete(callbackUrl);
}

Player Identity::signInWithBrowser(const std::function<void(const std::string&)>& openBrowser, const CancelToken& cancel, bool carryGuest)
{
    return browser_.withBrowser(openBrowser, cancel, carryGuest);
}

std::string Identity::appScheme() const
{
    return browser_.appScheme();
}

Player Identity::signInWithApp(const Authenticate& authenticate, const CancelToken& cancel, bool carryGuest)
{
    return browser_.withApp(authenticate, cancel, carryGuest);
}

Player Identity::signInWithPlatform(const std::string& provider, const Json& proof)
{
    return platformSignIn_.signIn(provider, proof);
}

DeviceLink Identity::startDeviceLink(const std::optional<std::string>& deviceName)
{
    return deviceLink_.start(deviceName);
}

Player Identity::finishDeviceLink(const DeviceLink& link, const CancelToken& cancel)
{
    return deviceLink_.finish(link, cancel);
}

void Identity::signOut()
{
    finishSignOut(beginSignOut());
}

SignOutTicket Identity::beginSignOut()
{
    return signOut_.begin();
}

bool Identity::finishSignOut(const SignOutTicket& ticket)
{
    return signOut_.finish(ticket);
}

bool Identity::holds(const SignOutTicket& ticket) const
{
    return state_.holds(ticket);
}
}  // namespace krtu::detail
