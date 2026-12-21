#include "ProgressSender.h"

#include <algorithm>
#include <tuple>

namespace krtu::detail
{
namespace
{
constexpr std::size_t maxRefusals = 200;

/// Refusals that say the stat or achievement itself is gone: what waits for it goes too.
bool keyGone(const std::string& code)
{
    return code == "unknown_stat" || code == "stat_retired" || code == "unknown_achievement" || code == "achievement_retired";
}

/// Refusals that say the leaderboard itself is gone: what waits for it goes too.
bool boardGone(const std::string& code)
{
    return code == "unknown_leaderboard" || code == "leaderboard_retired";
}

/// Where an op sent is held in the ledger.
struct Located
{
    std::string type;
    std::string key;
    std::vector<FrozenOp>* inFlight = nullptr;
};

Located locate(ProgressState& state, const std::string& opId)
{
    const auto holds = [&opId](const std::vector<FrozenOp>& list) {
        return std::any_of(list.begin(), list.end(), [&opId](const FrozenOp& op) { return op.opId == opId; });
    };
    for (auto& s : state.stats)
        if (holds(s.second.inFlight)) return Located{"stat", s.first, &s.second.inFlight};
    for (auto& u : state.unlocks)
        if (holds(u.second.inFlight)) return Located{"unlock", u.first, &u.second.inFlight};
    for (auto& b : state.scores)
        if (holds(b.second.inFlight)) return Located{"score", b.first, &b.second.inFlight};
    return Located{};
}
}  // namespace

void ProgressSender::resetBackoff()
{
    isolation_.release();
    notBefore_.store(0);
    backoffMs_.store(0);
}

std::vector<ProgressRefusal> ProgressSender::refusals() const
{
    std::lock_guard<std::mutex> lock(refusalsMutex_);
    return refusals_;
}

void ProgressSender::noteRefusal(const std::string& type, const std::string& key, const std::string& code)
{
    std::lock_guard<std::mutex> lock(refusalsMutex_);
    refusals_.push_back(ProgressRefusal{type, key, code});
    if (refusals_.size() > maxRefusals) refusals_.erase(refusals_.begin());
}

int ProgressSender::settle(const std::string& owner, const Json& results, std::set<std::string>& parked, ProgressFlushResult& output)
{
    int settled = 0;
    auto lock = ledger_.lockOf(owner);
    auto state = ledger_.load(owner);
    for (const auto& r : results.items())
    {
        // Results are matched by opId alone: the server's refusals carry the key but no type, and op_id_reused neither.
        const auto opId = r.getString("opId");
        if (!opId) continue;
        const auto found = locate(state, *opId);
        if (found.inFlight == nullptr) continue;
        // The leaderboards module is off: the score is not refused for good, it waits for the module.
        if (found.type == "score" && r.getString("status") == std::optional<std::string>("rejected") && r.getString("code") == std::optional<std::string>("module_disabled"))
        {
            parked.insert(*opId);
            continue;
        }
        found.inFlight->erase(std::remove_if(found.inFlight->begin(), found.inFlight->end(), [&opId](const FrozenOp& op) { return op.opId == *opId; }), found.inFlight->end());
        ++settled;
        if (r.getString("status") == std::optional<std::string>("rejected"))
        {
            const auto code = r.getString("code").value_or("rejected");
            noteRefusal(found.type, found.key, code);
            if (found.type == "score" ? boardGone(code) : keyGone(code))
            {
                if (found.type == "unlock") state.unlocks.erase(found.key);
                else if (found.type == "score") state.scores.erase(found.key);
                else state.stats.erase(found.key);
            }
            continue;
        }
        ++output.applied;
        const auto value = r.getNumber("value");
        if (found.type == "stat" && value) output.values[found.key] = *value;
    }
    ledger_.save(owner, state);
    return settled;
}

ProgressFlushResult ProgressSender::flush()
{
    ProgressFlushResult output;
    const auto owner = subject_();
    if (!owner)
    {
        output.stoppedBy = "signed_out";
        return output;
    }
    if (nowMs() < notBefore_.load())
    {
        output.stoppedBy = "waiting";
        return output;
    }
    ledger_.loadRules();
    // Score ops the server refused with `module_disabled` in this flush: frozen, not sent again before the next one.
    std::set<std::string> parked;
    // What the server refused with an error of its own in this flush.
    std::optional<std::string> refusedNow;
    for (int round = 0; round < 50; ++round)
    {
        std::vector<FrozenOp> ops;
        {
            auto lock = ledger_.lockOf(*owner);
            auto state = ledger_.load(*owner);
            ops = ledger_.freeze(state);
            ledger_.save(*owner, state);
        }
        ops.erase(std::remove_if(ops.begin(), ops.end(), [&parked](const FrozenOp& op) { return parked.count(op.opId) > 0; }), ops.end());
        if (ops.empty())
        {
            if (!parked.empty()) output.stoppedBy = "module_disabled";
            return output;
        }
        const auto now = nowMs();
        ops.erase(std::remove_if(ops.begin(), ops.end(), [this, now](const FrozenOp& op) { return isolation_.held(op.opId, now); }), ops.end());
        if (ops.empty())
        {
            // Only what the server refused alone is left, held for a pause: it waits for a later flush.
            output.stoppedBy = refusedNow ? *refusedNow : std::string("waiting");
            return output;
        }
        // What the server refused alone goes after the rest of its stat, and no more than it takes at once.
        std::set<std::string> late;
        for (const auto& op : ops)
            if (isolation_.suspected(op.opId)) late.insert(op.type + ":" + op.key);
        std::stable_partition(ops.begin(), ops.end(), [&late](const FrozenOp& op) { return late.count(op.type + ":" + op.key) == 0; });
        if (ops.size() > isolation_.limit()) ops.resize(isolation_.limit());
        std::vector<std::string> sentIds;
        for (const auto& op : ops) sentIds.push_back(op.opId);
        Answer answer;
        try
        {
            PlayerCall call;
            call.method = "POST";
            call.json = Json::object({{"platform", opts_.platform}, {"build", opts_.build}, {"ops", opsJson(ops)}});
            call.owner = *owner;
            answer = api_.player("/v1/me/progress", call);
        }
        catch (const Error& err)
        {
            if (err.status() == 500 && !err.authLayer())
            {
                // An error of the server's own: send fewer at once, send what it refused alone last, and never give it up.
                const auto verdict = isolation_.refused(sentIds);
                if (verdict == Refusal::Split) continue;
                if (verdict == Refusal::Park)
                {
                    refusedNow = err.code();
                    continue;
                }
            }
            notBefore_.store(nowMs() + queueWaitMs(err, backoffMs_));
            output.stoppedBy = err.code();
            return output;
        }
        isolation_.served(sentIds);
        backoffMs_.store(0);
        const auto parkedBefore = parked.size();
        const int settled = settle(*owner, answer.body()["results"], parked, output);
        if (settled == 0 && parked.size() == parkedBefore)
        {
            // An answer that settles none of the ops sent: keep them frozen and try again later.
            output.stoppedBy = "unanswered";
            return output;
        }
    }
    return output;
}
}  // namespace krtu::detail
