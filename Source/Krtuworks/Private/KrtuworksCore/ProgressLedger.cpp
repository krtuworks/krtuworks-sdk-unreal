#include "ProgressLedger.h"

#include <algorithm>
#include <cmath>
#include <stdexcept>

#include "KrtuworksCore/Crypto.h"
#include "ProgressFold.h"

namespace krtu::detail
{
namespace
{
constexpr std::size_t maxOps = 100;
constexpr std::size_t maxDetails = 64;
}  // namespace

std::string ProgressLedger::key(const std::string& owner) const
{
    return "krtu:" + opts_.clientId + ":progress:" + owner;
}

void ProgressLedger::loadRules()
{
    rules_.loadKinds();
    rules_.loadBoards();
}

SharedLock ProgressLedger::lockOf(const std::string& owner)
{
    return NamedLocks::take(key(owner), store_);
}

ProgressState ProgressLedger::load(const std::string& owner)
{
    const auto json = getJson(store_, key(owner));
    return json ? ProgressState::fromJson(*json) : ProgressState();
}

void ProgressLedger::save(const std::string& owner, ProgressState& state)
{
    for (auto it = state.stats.begin(); it != state.stats.end();)
    {
        if (it->second.inFlight.empty() && it->second.pending.empty()) it = state.stats.erase(it);
        else ++it;
    }
    for (auto it = state.unlocks.begin(); it != state.unlocks.end();)
    {
        if (it->second.inFlight.empty() && !it->second.pending) it = state.unlocks.erase(it);
        else ++it;
    }
    for (auto it = state.scores.begin(); it != state.scores.end();)
    {
        if (it->second.inFlight.empty() && it->second.pending.empty()) it = state.scores.erase(it);
        else ++it;
    }
    if (!state.stats.empty() || !state.unlocks.empty() || !state.scores.empty()) putJson(store_, key(owner), state.toJson());
    else store_.remove(key(owner));
}

void ProgressLedger::report(const std::string& type, const std::string& statKey, double value)
{
    if (!isStatKey(statKey)) throw std::invalid_argument("\"" + statKey + "\" is not a stat key (lowercase letters, digits, _ and ., at most 64)");
    if (!std::isfinite(value) || std::fabs(value) >= progressfold::maxValue) throw std::invalid_argument("a stat value is a finite number below 10^15");
    rules_.loadKinds();
    const auto owner = subject_().value_or(anonOwner);
    auto lock = NamedLocks::take(key(owner), store_);
    auto state = load(owner);
    auto& entry = state.stats[statKey];
    entry.pending.push_back(Contribution{type, value});
    entry.pending = progressfold::stats(entry.pending, rules_.kindOf(statKey));
    save(owner, state);
}

void ProgressLedger::unlock(const std::string& achievementKey)
{
    if (!isStatKey(achievementKey)) throw std::invalid_argument("\"" + achievementKey + "\" is not an achievement key");
    const auto owner = subject_().value_or(anonOwner);
    auto lock = NamedLocks::take(key(owner), store_);
    auto state = load(owner);
    auto& entry = state.unlocks[achievementKey];
    if (entry.inFlight.empty()) entry.pending = true;
    save(owner, state);
}

void ProgressLedger::queueScore(const std::string& boardKey, ScoreContribution contribution)
{
    rules_.loadBoards();
    const auto owner = subject_().value_or(anonOwner);
    auto lock = NamedLocks::take(key(owner), store_);
    auto state = load(owner);
    auto& entry = state.scores[boardKey];
    entry.pending.push_back(std::move(contribution));
    entry.pending = progressfold::scores(entry.pending, rules_.ruleOf(boardKey));
    save(owner, state);
}

void ProgressLedger::submitScore(const std::string& boardKey, std::int64_t value, const std::optional<std::string>& details)
{
    if (!isStatKey(boardKey)) throw std::invalid_argument("\"" + boardKey + "\" is not a leaderboard key (lowercase letters, digits, _ and ., at most 64)");
    if (value <= -static_cast<std::int64_t>(progressfold::maxValue) || value >= static_cast<std::int64_t>(progressfold::maxValue))
        throw std::invalid_argument("a score is a whole number below 10^15");
    if (details && (details->empty() || details->size() > maxDetails)) throw std::invalid_argument("score details are 1 to 64 bytes");
    queueScore(boardKey, ScoreContribution{static_cast<double>(value), details ? std::optional<std::string>(base64(*details)) : std::nullopt, false});
}

void ProgressLedger::importScore(const std::string& boardKey, std::int64_t value)
{
    queueScore(boardKey, ScoreContribution{static_cast<double>(value), std::nullopt, true});
}

int ProgressLedger::waiting(const std::string& owner)
{
    const auto state = load(owner);
    std::size_t count = 0;
    for (const auto& s : state.stats) count += s.second.inFlight.size() + s.second.pending.size();
    for (const auto& u : state.unlocks) count += u.second.inFlight.size() + (u.second.pending ? 1 : 0);
    for (const auto& b : state.scores) count += b.second.inFlight.size() + b.second.pending.size();
    return static_cast<int>(count);
}

void ProgressLedger::move(const std::string& from, const std::string& to)
{
    if (from == to) return;
    rules_.loadKinds();
    rules_.loadBoards();
    const auto& first = from < to ? from : to;
    const auto& second = from < to ? to : from;
    auto firstLock = NamedLocks::take(key(first), store_);
    auto secondLock = NamedLocks::take(key(second), store_);
    auto source = load(from);
    if (freezeAll(source)) save(from, source);
    auto target = load(to);
    const auto add = [](std::vector<FrozenOp>& into, const std::vector<FrozenOp>& ops) {
        for (const auto& op : ops)
        {
            const auto held = std::any_of(into.begin(), into.end(), [&op](const FrozenOp& h) { return h.opId == op.opId; });
            if (!held) into.push_back(op);
        }
    };
    for (const auto& s : source.stats) add(target.stats[s.first].inFlight, s.second.inFlight);
    for (const auto& u : source.unlocks)
    {
        auto& t = target.unlocks[u.first];
        add(t.inFlight, u.second.inFlight);
        if (!t.inFlight.empty()) t.pending = false;
    }
    for (const auto& b : source.scores) add(target.scores[b.first].inFlight, b.second.inFlight);
    save(to, target);
    store_.remove(key(from));
}

bool ProgressLedger::freezeAll(ProgressState& state) const
{
    bool frozen = false;
    for (auto& s : state.stats)
    {
        for (const auto& c : progressfold::stats(s.second.pending, rules_.kindOf(s.first))) s.second.inFlight.push_back(FrozenOp{uuidV7(), "stat", s.first, c.value, std::nullopt, false});
        frozen = frozen || !s.second.pending.empty();
        s.second.pending.clear();
    }
    for (auto& u : state.unlocks)
    {
        if (u.second.pending && u.second.inFlight.empty()) u.second.inFlight.push_back(FrozenOp{uuidV7(), "unlock", u.first, std::nullopt, std::nullopt, false});
        frozen = frozen || u.second.pending;
        u.second.pending = false;
    }
    for (auto& b : state.scores)
    {
        for (const auto& c : progressfold::scores(b.second.pending, rules_.ruleOf(b.first))) b.second.inFlight.push_back(FrozenOp{uuidV7(), "score", b.first, c.value, c.details, c.fromPlatform});
        frozen = frozen || !b.second.pending.empty();
        b.second.pending.clear();
    }
    return frozen;
}

std::vector<FrozenOp> ProgressLedger::freeze(ProgressState& state) const
{
    std::vector<FrozenOp> ops;
    for (auto& s : state.stats)
    {
        if (s.second.inFlight.empty() && !s.second.pending.empty())
        {
            s.second.pending = progressfold::stats(s.second.pending, rules_.kindOf(s.first));
            const auto next = s.second.pending.front();
            s.second.pending.erase(s.second.pending.begin());
            s.second.inFlight.push_back(FrozenOp{uuidV7(), "stat", s.first, next.value, std::nullopt, false});
        }
        ops.insert(ops.end(), s.second.inFlight.begin(), s.second.inFlight.end());
    }
    for (auto& u : state.unlocks)
    {
        if (u.second.inFlight.empty() && u.second.pending)
        {
            u.second.inFlight.push_back(FrozenOp{uuidV7(), "unlock", u.first, std::nullopt, std::nullopt, false});
            u.second.pending = false;
        }
        ops.insert(ops.end(), u.second.inFlight.begin(), u.second.inFlight.end());
    }
    for (auto& b : state.scores)
    {
        if (b.second.inFlight.empty() && !b.second.pending.empty())
        {
            b.second.pending = progressfold::scores(b.second.pending, rules_.ruleOf(b.first));
            const auto next = b.second.pending.front();
            b.second.pending.erase(b.second.pending.begin());
            FrozenOp op{uuidV7(), "score", b.first, next.value, next.details, next.fromPlatform};
            b.second.inFlight.push_back(std::move(op));
        }
        ops.insert(ops.end(), b.second.inFlight.begin(), b.second.inFlight.end());
    }
    if (ops.size() > maxOps) ops.resize(maxOps);
    return ops;
}

void ProgressLedger::drop(const std::string& owner)
{
    auto lock = NamedLocks::take(key(owner), store_);
    store_.remove(key(owner));
}
}  // namespace krtu::detail
