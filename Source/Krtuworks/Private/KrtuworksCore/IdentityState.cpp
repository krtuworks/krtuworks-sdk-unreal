#include "IdentityState.h"

#include <algorithm>

namespace krtu::detail
{
IdentityState::IdentityState(const Resolved& opts, KeyValueStore& store, KeyValueStore& secrets, IdentityListeners& listeners)
    : opts_(opts), store_(store), secrets_(secrets), listeners_(listeners), notices_(listeners), note_(store, opts.clientId, secrets.processScope())
{
}

std::string IdentityState::key(const std::string& name) const
{
    return "krtu:" + opts_.clientId + ":" + name;
}

std::string IdentityState::lockName() const
{
    return "krtu:" + opts_.clientId + ":identity";
}

IdentitySection IdentityState::lockIdentity()
{
    return notices_.open(NamedLocks::take(lockName(), secrets_.processScope()));
}

Player IdentityState::playerOf(const StoredTokens& tokens)
{
    Player p;
    p.kind = tokens.kind == "account" ? PlayerKind::Account : PlayerKind::Guest;
    p.subject = tokens.subject;
    p.username = tokens.username;
    p.picture = tokens.picture;
    return p;
}

std::optional<Player> IdentityState::load()
{
    // Reading the stored identity, judging it by the note and removing it is one step under the identity lock: a sign-in another client writes
    // meanwhile is never taken for the identity read before it.
    auto identityLock = lockIdentity();
    auto loaded = loadTokens();
    if (loaded)
    {
        // A subject the erasure note names is never a player: its identity stayed only because the store refused to remove it. A note that cannot be
        // read leaves the stored identity unjudged: it is not the player of this launch, and nothing of it is removed.
        const auto says = noteSays(loaded->subject);
        if (says == NoteSays::Unreadable) withhold(loaded->subject);
        else if (says == NoteSays::Named)
        {
            try
            {
                secrets_.remove(key("tokens"));
            }
            catch (...)
            {
                withhold(loaded->subject);
            }
        }
        if (says != NoteSays::NotNamed) loaded.reset();
    }
    std::lock_guard<std::mutex> lock(stateMutex_);
    tokens_ = loaded;
    if (!tokens_) return std::nullopt;
    return playerOf(*tokens_);
}

void IdentityState::adoptFromAnotherInstance(const StoredTokens& stored)
{
    const auto changed = otherThanHeld(stored);
    adopt(stored);
    if (!changed) return;
    const auto made = playerOf(stored);
    emit(IdentityChange{made.kind == PlayerKind::Guest ? "guest" : "signed_in", made, false, false, std::nullopt, std::nullopt, std::nullopt});
}

std::optional<Player> IdentityState::player() const
{
    std::lock_guard<std::mutex> lock(stateMutex_);
    if (!tokens_) return std::nullopt;
    return playerOf(*tokens_);
}

PlayerTurn IdentityState::turn() const
{
    std::lock_guard<std::mutex> lock(stateMutex_);
    PlayerTurn turn;
    if (tokens_) turn.subject = tokens_->subject;
    turn.generation = generation_.load();
    return turn;
}

std::optional<StoredTokens> IdentityState::held() const
{
    std::lock_guard<std::mutex> lock(stateMutex_);
    return tokens_;
}

bool IdentityState::otherThanHeld(const StoredTokens& stored) const
{
    std::lock_guard<std::mutex> lock(stateMutex_);
    return !tokens_ || tokens_->subject != stored.subject;
}

bool IdentityState::holds(const SignOutTicket& ticket) const
{
    std::lock_guard<std::mutex> lock(stateMutex_);
    return (tokens_ ? std::optional<std::string>(tokens_->subject) : std::nullopt) == ticket.subject && (tokens_ ? tokens_->signIn : std::nullopt) == ticket.signIn;
}

std::optional<StoredTokens> IdentityState::loadTokens()
{
    std::optional<Unsaved> waiting;
    {
        std::lock_guard<std::mutex> lock(stateMutex_);
        waiting = unsaved_;
    }
    if (waiting)
    {
        std::optional<StoredTokens> seen;
        try
        {
            const auto json = getJson(secrets_, key("tokens"));
            seen = json ? StoredTokens::fromJson(*json) : std::nullopt;
        }
        catch (...)
        {
            return waiting->next;
        }
        // What is stored has changed since the write failed: it is the newer state, and the held write is dropped.
        if (sameRecord(seen, waiting->over) || sameRecord(seen, waiting->next))
        {
            std::optional<StoredTokens> over;
            if (!persist(waiting->next, waiting->ended, waiting->over, over)) return waiting->next;
        }
        std::lock_guard<std::mutex> lock(stateMutex_);
        unsaved_.reset();
    }
    const auto json = getJson(secrets_, key("tokens"));
    const auto stored = json ? StoredTokens::fromJson(*json) : std::nullopt;
    if (!stored) return std::nullopt;
    std::lock_guard<std::mutex> lock(stateMutex_);
    if (retained_.count(stored->subject) || withheld_.count(stored->subject)) return std::nullopt;
    return stored;
}

bool IdentityState::sameRecord(const std::optional<StoredTokens>& a, const std::optional<StoredTokens>& b)
{
    if (!a || !b) return a.has_value() == b.has_value();
    return a->subject == b->subject && a->signIn == b->signIn && a->accessToken == b->accessToken && a->refreshToken == b->refreshToken;
}

bool IdentityState::endsSession(const StoredTokens& stored, const EndedSession& ended)
{
    return ended.subject && stored.subject == *ended.subject && (!ended.signIn || stored.signIn == ended.signIn);
}

IdentityState::NoteSays IdentityState::noteSays(const std::string& subject)
{
    try
    {
        const auto named = note_.named();
        return std::find(named.begin(), named.end(), subject) != named.end() ? NoteSays::Named : NoteSays::NotNamed;
    }
    catch (...)
    {
        return NoteSays::Unreadable;
    }
}

void IdentityState::withhold(const std::string& subject)
{
    std::lock_guard<std::mutex> lock(stateMutex_);
    withheld_.insert(subject);
}

bool IdentityState::release(const std::string& subject, bool lockHeld)
{
    std::optional<IdentitySection> lock;
    if (!lockHeld) lock.emplace(lockIdentity());
    try
    {
        const auto tokens = getJson(secrets_, key("tokens"));
        const auto stored = tokens ? StoredTokens::fromJson(*tokens) : std::nullopt;
        if (stored && stored->subject == subject) secrets_.remove(key("tokens"));
        const auto deviceKey = loadDeviceKey();
        if (deviceKey && deviceKey->subject == subject) removeDeviceKey();
        std::lock_guard<std::mutex> state(stateMutex_);
        if (unsaved_ && !unsaved_->next) unsaved_.reset();
        withheld_.erase(subject);
        return true;
    }
    catch (...)
    {
        return false;
    }
}

bool IdentityState::noteDeleted(const std::string& subject)
{
    const bool noted = note_.settle(subject, true);
    std::lock_guard<std::mutex> lock(stateMutex_);
    if (noted) retained_.erase(subject);
    else retained_.insert(subject);
    return noted;
}

bool IdentityState::noteIfRetained(const std::optional<std::string>& subject)
{
    if (!subject) return true;
    {
        std::lock_guard<std::mutex> lock(stateMutex_);
        if (!retained_.count(*subject)) return true;
    }
    return noteDeleted(*subject);
}

void IdentityState::endInMemory()
{
    PlayerTurn leaving;
    {
        std::lock_guard<std::mutex> lock(stateMutex_);
        if (!tokens_) return;
        leaving.subject = tokens_->subject;
        leaving.generation = generation_.load();
    }
    listeners_.announceChanging(leaving);
    std::lock_guard<std::mutex> lock(stateMutex_);
    ++generation_;
    tokens_.reset();
    unsaved_.reset();
}

bool IdentityState::firstTellOfDeleted(const std::string& id)
{
    std::lock_guard<std::mutex> lock(stateMutex_);
    return announced_.insert(id).second;
}

bool IdentityState::persist(const std::optional<StoredTokens>& next, const std::optional<EndedSession>& ended, const std::optional<StoredTokens>& prior,
                            std::optional<StoredTokens>& over)
{
    // The one token slot holds the identity of a deleted account whose note the store refused: nothing overwrites or removes it before that
    // note is written (tried again here), so the device always holds the note or that identity.
    over = prior;
    try
    {
        const auto json = getJson(secrets_, key("tokens"));
        const auto seen = json ? StoredTokens::fromJson(*json) : std::nullopt;
        over = seen;
        bool kept = false;
        if (seen)
        {
            std::lock_guard<std::mutex> lock(stateMutex_);
            kept = retained_.count(seen->subject) > 0;
        }
        const bool safe = !kept || noteDeleted(seen->subject);
        if (next)
        {
            if (!safe) return false;
            putJson(secrets_, key("tokens"), next->toJson());
        }
        else if (safe && seen && (!ended || endsSession(*seen, *ended))) secrets_.remove(key("tokens"));
        return true;
    }
    catch (...)
    {
        return false;
    }
}

void IdentityState::adopt(const std::optional<StoredTokens>& next, const std::optional<EndedSession>& ended)
{
    PlayerTurn leaving;
    std::optional<StoredTokens> prior;
    const auto changes = [&] {
        std::lock_guard<std::mutex> lock(stateMutex_);
        if (tokens_) leaving.subject = tokens_->subject;
        prior = tokens_;
        leaving.generation = generation_.load();
        return leaving.subject != (next ? std::optional<std::string>(next->subject) : std::nullopt);
    }();
    if (changes) listeners_.announceChanging(leaving);
    // Memory first: a refresh token is single use, so tokens the server just handed out exist nowhere else. A store that refuses them is
    // written again before the next read of the stored tokens, and read from here meanwhile.
    std::optional<StoredTokens> over;
    const bool stored = persist(next, ended, prior, over);
    std::lock_guard<std::mutex> lock(stateMutex_);
    const auto before = tokens_ ? std::optional<std::string>(tokens_->subject) : std::nullopt;
    const auto after = next ? std::optional<std::string>(next->subject) : std::nullopt;
    if (before != after)
    {
        ++generation_;
        merging_ = false;
    }
    tokens_ = next;
    if (next) withheld_.erase(next->subject);
    if (stored) unsaved_.reset();
    else unsaved_ = Unsaved{next, over, ended};
}

IdentityMeta IdentityState::meta()
{
    const auto json = getJson(store_, key("meta"));
    auto out = json ? IdentityMeta::fromJson(*json) : IdentityMeta();
    for (const auto& owner : owedOwners_) addWaiting(out, owner);
    if (owedSignedIn_)
    {
        out.guestRequest.reset();
        out.signedOutByPlayer = false;
    }
    return out;
}

void IdentityState::saveMeta(const IdentityMeta& value)
{
    putJson(store_, key("meta"), value.toJson());
    owedOwners_.clear();
    owedSignedIn_ = false;
}

void IdentityState::saveSignInRecord(IdentityMeta value, const std::optional<std::string>& waiting)
{
    value.guestRequest.reset();
    value.signedOutByPlayer = false;
    try
    {
        saveMeta(value);
    }
    catch (...)
    {
        owedSignedIn_ = true;
        if (waiting) owedOwners_.insert(*waiting);
    }
}

void IdentityState::oweOwner(const std::string& subject)
{
    owedOwners_.insert(subject);
}

std::vector<std::string> IdentityState::waitingOwners()
{
    return meta().waitingOwners;
}

void IdentityState::forgetWaitingOwner(const std::string& subject, bool retiredKey)
{
    auto lock = lockIdentity();
    if (retiredKey)
    {
        forgetOwnerLocked(subject);
        return;
    }
    auto current = meta();
    current.waitingOwners.erase(std::remove(current.waitingOwners.begin(), current.waitingOwners.end(), subject), current.waitingOwners.end());
    owedOwners_.erase(subject);
    saveMeta(current);
}

void IdentityState::forgetOwnerLocked(const std::string& subject)
{
    auto current = meta();
    current.waitingOwners.erase(std::remove(current.waitingOwners.begin(), current.waitingOwners.end(), subject), current.waitingOwners.end());
    owedOwners_.erase(subject);
    saveMeta(current);
    const auto deviceKey = loadDeviceKey();
    if (deviceKey && deviceKey->subject == subject) removeDeviceKey();
}

void IdentityState::addWaiting(IdentityMeta& meta, const std::string& subject)
{
    if (std::find(meta.waitingOwners.begin(), meta.waitingOwners.end(), subject) == meta.waitingOwners.end()) meta.waitingOwners.push_back(subject);
}

std::optional<std::string> IdentityState::noteLeftGuest(IdentityMeta& meta, const StoredTokens& next, const std::optional<std::string>& carried)
{
    if (!carried || *carried == next.subject) return std::nullopt;
    addWaiting(meta, *carried);
    return carried;
}

std::optional<DeviceKey> IdentityState::loadDeviceKey()
{
    const auto json = getJson(secrets_, key("deviceKey"));
    return json ? DeviceKey::fromJson(*json) : std::nullopt;
}

void IdentityState::saveDeviceKey(const DeviceKey& deviceKey)
{
    putJson(secrets_, key("deviceKey"), deviceKey.toJson());
}

void IdentityState::removeDeviceKey()
{
    secrets_.remove(key("deviceKey"));
}

void IdentityState::noteMerging(const std::string& subject)
{
    const auto current = player();
    if (!current || current->subject != subject || merging_.exchange(true)) return;
    emit(IdentityChange{"merging", current, false, false, std::nullopt, std::nullopt, std::nullopt});
}

void IdentityState::noteMergeEnded(const std::string& subject)
{
    if (!merging_.load()) return;
    const auto current = player();
    if (!current || current->subject != subject || !merging_.exchange(false)) return;
    emit(IdentityChange{"merging_ended", current, false, false, std::nullopt, std::nullopt, std::nullopt});
}
}  // namespace krtu::detail
