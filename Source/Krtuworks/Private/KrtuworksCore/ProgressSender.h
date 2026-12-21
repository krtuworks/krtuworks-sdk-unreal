#pragma once

#include <atomic>
#include <cstdint>
#include <functional>
#include <mutex>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include "Api.h"
#include "ProgressLedger.h"
#include "Refusals.h"

namespace krtu::detail
{
/// Sends the signed-in player's ops until nothing waits or a send fails. Answers per op: applied and duplicate end the op; a refusal for good
/// ends it too (and everything waiting for a stat, achievement or leaderboard that no longer exists); `module_disabled` on a score and anything
/// else keep it frozen for the next flush. A score op refused with `module_disabled` is parked for the rest of the flush (it stays frozen, and
/// the flush says `stoppedBy` `module_disabled` once nothing else is left to send). The wait after a failure is two atomics; `refusalsMutex_`
/// guards the refusals the game can read and is a leaf. Each change of the ledger is under the ledger's named lock, taken twice per round and
/// never while the request is on its way.
class ProgressSender
{
public:
    ProgressSender(const Resolved& opts, Api& api, ProgressLedger& ledger, std::function<std::optional<std::string>()> subject)
        : opts_(opts), api_(api), ledger_(ledger), subject_(std::move(subject))
    {
    }

    ProgressFlushResult flush();
    void resetBackoff();
    std::vector<ProgressRefusal> refusals() const;

private:
    /// What the answer says of each op sent; the ledger is changed under its lock. `parked`: score ops refused with `module_disabled`.
    /// The number of ops it settled.
    int settle(const std::string& owner, const Json& results, std::set<std::string>& parked, ProgressFlushResult& output);
    void noteRefusal(const std::string& type, const std::string& key, const std::string& code);

    const Resolved& opts_;
    Api& api_;
    ProgressLedger& ledger_;
    std::function<std::optional<std::string>()> subject_;
    /// Which op the server refuses for ever (a 500 that no wait changes): it goes behind the others, held for a pause, and is kept and sent again, never given up.
    Refusals isolation_{100, true};
    std::atomic<std::int64_t> notBefore_{0};
    std::atomic<std::int64_t> backoffMs_{0};
    mutable std::mutex refusalsMutex_;
    std::vector<ProgressRefusal> refusals_;
};
}  // namespace krtu::detail
