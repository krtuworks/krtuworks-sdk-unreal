#pragma once

#include <memory>
#include <string>
#include <vector>

#include "KrtuworksCore/ProcessScope.h"
#include "KrtuworksCore/Store.h"

namespace krtu::detail
{
/// The durable note "these owners are to be erased": one list under one key, changed under one named lock that holds across the processes that share the store (a leaf): two processes erasing two accounts never lose an entry. The device keeps either this
/// note or the identity of the deleted account until the erasure is done, so a launch that finds either one goes on.
class ErasureNote
{
public:
    ErasureNote(KeyValueStore& store, const std::string& clientId, std::shared_ptr<ProcessScope> scope);

    /// Every subject the note names; throws when the store cannot be read.
    std::vector<std::string> named();
    /// Puts `subject` on the note (or takes it off): true when the store took the change, false when it refused and the note is as it was.
    bool settle(const std::string& subject, bool wanted);

private:
    KeyValueStore& store_;
    std::string key_;
    std::shared_ptr<ProcessScope> scope_;
};
}  // namespace krtu::detail
