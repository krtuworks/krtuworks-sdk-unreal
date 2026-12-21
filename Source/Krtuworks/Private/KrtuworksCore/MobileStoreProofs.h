#pragma once

#include <array>
#include <cstdint>
#include <functional>
#include <set>
#include <string>
#include <vector>

#include "MobileStoreDuplicates.h"
#include "MobileStorePlumbing.h"
#include "MobileStoreRecords.h"

namespace krtu::detail
{
/// The store transaction's proof: sent to the server, and the store transaction finished only with the server's grant receipt. Never finished without a grant.
class MobileStoreProofs : public MobileStorePlumbing
{
public:
    /// `receipt` makes the server's grant receipt for a grant id: only the store facade may, so a bridge cannot finish a transaction the server did not grant.
    MobileStoreProofs(const MobileStorePlumbing& plumbing, MobileStoreRecords& records, MobileStoreDuplicates& duplicates, std::function<ServerGrantReceipt(const std::string& grantId)> receipt);

    /// The waits before each repeat of a transaction whose answer was lost.
    static constexpr std::array<std::int64_t, 2> proofRetryWaitsMs{500, 1500};

    /// Sends the transaction for the purchase; when the server's answer carries the receipt the store transaction is finished.
    Purchase submitProof(const std::string& purchaseId, const StoreProof& proof);
    /// Asks the server to read the store again; a purchase that completed finishes its unfinished store transaction (through the proof).
    Purchase sync(const std::string& purchaseId);
    Settled sendProof(const std::string& owner, int turn, const std::string& purchaseId, const StoreProof& proof);
    /// Finishes the store transaction when the server's answer carries its receipt or, for an App Store transaction, says its outcome is
    /// recorded for good (`finish`); never otherwise. True when it was finished.
    bool finishWith(const StoreProof& proof, const Settled& answer);
    bool finishInStore(const StoreProof& proof, const std::string& grantId);
    std::vector<StoreProof> unfinished();
    /// Sends every unfinished store transaction of `purchase`'s product to it and finishes the ones the server grants; true when none is left unfinished.
    bool settleFromStore(const std::string& owner, int turn, const Purchase& purchase);
    bool settleProof(const std::string& owner, int turn, const std::string& purchaseId, const StoreProof& proof, std::set<std::string>& handled);

private:
    MobileStoreRecords& records_;
    MobileStoreDuplicates& duplicates_;
    std::function<ServerGrantReceipt(const std::string&)> receipt_;
};
}  // namespace krtu::detail
