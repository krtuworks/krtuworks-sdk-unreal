#pragma once

#include <array>
#include <cstdint>
#include <set>
#include <string>

#include "EconomyCalls.h"
#include "EconomyPurchases.h"
#include "EconomyRecords.h"

namespace krtu::detail
{
/// At a Steam player's arrival: every purchase this device started and did not finish is found and the server asked to settle it
/// (Steam approved: it completes; still waiting: it stays). A record without the purchase's id is searched by its request id; an empty
/// answer is no proof the request never arrived, so it is asked again after 5, 15, 45 and 120 seconds and the record is dropped only by
/// an empty answer at least 120 seconds after the first empty one. Then every unfinished purchase the server lists is settled the same
/// way. Nothing is cancelled here. It keeps no state of its own.
class EconomyRecovery
{
public:
    /// The waits between the launch's searches for a purchase whose first answer never came.
    static constexpr std::array<std::int64_t, 4> searchWaitsMs{5000, 15000, 45000, 120000};
    /// A record is dropped only by an empty search this long after the first empty one.
    static constexpr std::int64_t emptyForMs = 120000;

    EconomyRecovery(const Resolved& opts, const CancelToken& stop, const EconomyCalls& calls, EconomyRecords& records, EconomyPurchases& purchases)
        : opts_(opts), stop_(stop), calls_(calls), records_(records), purchases_(purchases)
    {
    }

    /// Runs to its end on the calling thread (the client posts it to a worker of its own).
    void recover();

private:
    void recoverRecord(const std::string& owner, int turn, const std::string& requestId, Json value, std::set<std::string>& settled);

    const Resolved& opts_;
    CancelToken stop_;
    const EconomyCalls& calls_;
    EconomyRecords& records_;
    EconomyPurchases& purchases_;
};
}  // namespace krtu::detail
