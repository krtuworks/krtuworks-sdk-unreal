#pragma once

#include <cstdint>
#include <map>
#include <mutex>
#include <set>
#include <string>
#include <vector>

#include "MobileStoreDuplicates.h"
#include "MobileStorePlumbing.h"
#include "MobileStoreProofs.h"
#include "MobileStoreRecords.h"

namespace krtu::detail
{
/// Finding the store's transactions again: the restore the player asks for, and the recovery at a phone player's arrival.
class MobileStoreRestore : public MobileStorePlumbing
{
public:
    MobileStoreRestore(const MobileStorePlumbing& plumbing, MobileStoreRecords& records, MobileStoreDuplicates& duplicates, MobileStoreProofs& proofs);

    /// A purchase whose first answer never came is looked for in the server's list; a record this old that is not there is dropped.
    static constexpr std::int64_t unseenForMs = 120000;
    static constexpr int restorePiece = 20;
    /// The server answers 100 transactions a minute (`429 too_many_store_reads` with `retryAfter`): a piece refused for it is asked again once
    /// the server says so, at most this many times in a row and never after a wait longer than `longestRateWaitMs`.
    static constexpr int rateWaitsPerPiece = 3;
    static constexpr std::int64_t longestRateWaitMs = 120000;

    /// Sends the transactions the store knows (unfinished and history) in pieces of 20, paced by the server's limit. What the server
    /// has not answered by the time it gives up is `PENDING` (reason `too_many_store_reads` or the failure's code); the next restore
    /// goes on from there, skipping what the server already recorded for good.
    std::vector<StoreRestoreEntry> restore();
    /// At a phone player's arrival: every transaction the store shows unfinished is sent (the server answers the same receipt)
    /// and finished with it, then the purchases this device started are settled. Runs to its end on the calling thread.
    void recover();

private:
    /// What a run sent: the answers, and the indexes it never got to (with why) once the server's limit or a failure stopped it.
    struct Run
    {
        std::vector<StoreRestoreEntry> entries;
        std::vector<int> unreached;
        std::string stoppedBy;
    };

    Run restoreProofs(const std::string& owner, int turn, const std::vector<StoreProof>& proofs, const std::set<std::string>& unfinishedKeys);
    /// The transactions the server recorded for good in an unfinished restore of this player, by owner and transaction.
    std::optional<StoreRestoreEntry> recorded(const std::string& owner, const std::string& transaction);
    void record(const std::string& owner, const std::string& transaction, const StoreRestoreEntry& entry);
    void forgetRecorded(const std::string& owner);
    void recoverRecord(const std::string& owner, int turn, const std::string& requestId, const Json& value, const std::set<std::string>& handled);

    MobileStoreRecords& records_;
    MobileStoreDuplicates& duplicates_;
    MobileStoreProofs& proofs_;
    std::mutex recordedMutex_;
    std::map<std::string, StoreRestoreEntry> recorded_;
};
}  // namespace krtu::detail
