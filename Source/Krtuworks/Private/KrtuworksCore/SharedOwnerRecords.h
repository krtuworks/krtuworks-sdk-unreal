#pragma once

#include <string>

#include "OwnerData.h"
#include "OwnerKeys.h"

namespace krtu::detail
{
/// What the device keeps for a deleted account inside records that several owners share: its lines go (one line of `ownerkeys::sharedRecords()` per record).
class SharedOwnerRecords : public OwnerData
{
public:
    SharedOwnerRecords(KeyValueStore& store, std::string clientId) : store_(store), clientId_(std::move(clientId)) {}

    void adoptAnonymous(const std::string&) override {}
    void merged(const std::string&, const std::string&) override {}
    void deleted(const std::string& owner) override
    {
        ownerkeys::removeFromSharedRecords(store_, clientId_, [&owner](const std::string& who) { return who == owner; });
    }

private:
    KeyValueStore& store_;
    std::string clientId_;
};
}  // namespace krtu::detail
