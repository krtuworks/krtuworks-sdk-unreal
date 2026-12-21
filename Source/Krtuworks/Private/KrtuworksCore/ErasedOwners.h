#pragma once

#include <condition_variable>
#include <functional>
#include <memory>
#include <mutex>
#include <set>
#include <string>

#include "KrtuworksCore/Store.h"

namespace krtu::detail
{
/// The fence of an erasure. A save, a queued event or a report is made for its owner some time before it reaches the store (hashing, numbering, a
/// timer, another thread); when the owner's account is erased in between, the write would land after the erasure said it was done. The store the SDK
/// works on is wrapped here: `fence(owner)` waits for the writes of that owner already under way and from then on every write that belongs to the
/// owner is dropped, so what the erasure deletes is all there will ever be. An owner is erased for good (a deleted account never plays again), so the
/// fence is kept as long as the process runs. Its one mutex is a leaf: no store call and no other lock is taken under it.
///
/// Another client on the same store (another copy of the game) is told by a permanent mark in the store, written before the erasure deletes anything: a
/// write for an owner (see `OwnerKeys.h`) looks for the mark once it has landed and takes itself away when it finds it (and the account counts as deleted
/// for this client too), so a write that was held while the other client erased lands for nothing. A write that names no owner costs no read. `sweep`
/// finishes what a client that died left.
class ErasedOwners
{
public:
    /// Whether the account of `owner` is erased on this device.
    bool has(const std::string& owner) const;
    /// From now on nothing is written for `owner`; returns once what was being written has ended. The mark for the other clients is written first;
    /// the answer is whether the mark is in the store (written and read back): without it another client's late write is not recognised, so the erasure
    /// is not finished and is asked again. This client's own fence holds either way.
    bool fence(const std::string& owner);
    /// `told` is called once for an owner this client learns of from another client's mark: the account is deleted, the same as if the server had said so.
    /// It runs on the thread of the write that learned it, with no lock of the fence held.
    void onLearned(std::function<void(const std::string&)> told);
    /// Deletes what a client left for an owner that another one erased (and that this one has not heard of), the lines of that owner in shared records included: run at the start.
    void sweep();
    /// `inner` with the fence in front of its writes; `clientId` names the keys of this SDK instance.
    std::shared_ptr<KeyValueStore> guard(std::shared_ptr<KeyValueStore> inner, const std::string& clientId);

private:
    friend class GuardedStore;
    struct Writing
    {
        std::string key;
        std::string value;
    };

    static bool belongsTo(const std::string& owner, const std::string& key, const std::string& value);
    std::string markOf(const std::string& owner) const;
    /// Whether another client's mark of `owner` is in the store; a positive answer is kept.
    bool marked(const std::string& owner);

    mutable std::mutex mutex_;
    std::condition_variable ended_;
    std::set<std::string> erased_;
    std::set<const Writing*> writing_;
    std::string clientId_;
    std::shared_ptr<KeyValueStore> inner_;
    std::function<void(const std::string&)> learned_ = [](const std::string&) {};
};
}  // namespace krtu::detail
