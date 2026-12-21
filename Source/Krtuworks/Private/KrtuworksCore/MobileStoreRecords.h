#pragma once

#include <functional>
#include <optional>
#include <string>

#include "MobileStorePlumbing.h"

namespace krtu::detail
{
/// The purchases this device started, kept per player until their store transaction is finished: what the next launch settles.
class MobileStoreRecords : public MobileStorePlumbing
{
public:
    explicit MobileStoreRecords(const MobileStorePlumbing& plumbing);

    static constexpr std::size_t recordsKept = 4;

    std::string recordsKey(const std::string& owner) const;
    Json records(const std::string& owner);
    void record(const std::string& owner, const std::string& requestId, const std::optional<Json>& value);
    void updateRecord(const std::string& owner, const std::string& requestId, const std::function<void(Json&)>& change);
    /// Drops the records of the purchase.
    void forget(const std::string& owner, const std::string& purchaseId);
    /// Drops every record of the player.
    void dropOwner(const std::string& owner);

private:
    /// One change of the player's records at a time, in this process and in every process that shares the store: each one reads them and writes them back.
    SharedLock hold(const std::string& owner);
};
}  // namespace krtu::detail
