#pragma once

#include <functional>
#include <cstdint>
#include <map>
#include <mutex>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include "FilesModel.h"

namespace krtu::detail
{
/// The saves kept on this device until the server has them (one record per upload, and when it was last sent in a key of its own), and the
/// count of saves started per slot that a read compares before and after. `revisionsMutex_` guards that count and is a leaf; the order of saves
/// made in one millisecond is an atomic.
class FilesUploads
{
public:
    /// `erased` says whether the owner's account is erased on this device: a save of such an owner is not kept.
    FilesUploads(const Resolved& opts, KeyValueStore& store, std::function<bool(const std::string&)> erased) : opts_(opts), store_(store), erased_(std::move(erased)) {}

    /// One lane per player, slot and device: its saves go one at a time, oldest first.
    std::string laneName(const PendingUpload& upload) const;
    /// The section of one lane (what is sent in order for one slot), across clients and processes on one store.
    SharedLock lockLane(const PendingUpload& upload);
    /// Whether `a` was saved before `b`: by their numbers, never by the device's clock (a clock set wrong, or corrected when the network returns,
    /// must not let an older save replace a newer one). A save made before saves were numbered is older than every numbered one and is
    /// ordered among its kind by its clock time.
    static bool before(const PendingUpload& a, const PendingUpload& b);
    /// The next number of `upload`'s lane: above the last one given on this device, which is kept in the store apart from the saves themselves
    /// (they leave it when sent, the number does not), under a lock every client on the store shares.
    std::int64_t nextOrder(const PendingUpload& upload);

    void put(const PendingUpload& upload);
    std::optional<PendingUpload> get(const std::string& uploadId);
    std::vector<PendingUpload> all();
    /// The store's uploads of `upload`'s lane, oldest first.
    std::vector<PendingUpload> lane(const PendingUpload& upload);
    /// Removes the upload and when it was sent.
    void forget(const std::string& uploadId);
    /// Removes every upload of `owner`; the ids that went.
    std::set<std::string> forgetOwner(const std::string& owner);
    /// When the upload was last sent; nothing when it never was.
    std::optional<std::int64_t> sentAt(const PendingUpload& upload);
    void markSent(const PendingUpload& upload, std::int64_t at);
    void unmarkSent(const std::string& uploadId);
    /// Removes the uploads that cannot be read and the sent-time keys whose upload is gone (orphans); gives the ids of the uploads that are kept.
    std::set<std::string> idsWithoutOrphans();

    /// Per slot (and device), bumped by every save started here: a read compares it before and after.
    int revision(const std::string& slot, const std::optional<std::string>& device) const;
    void bumpRevision(const std::string& slot, const std::optional<std::string>& device);

private:
    std::string prefix() const;
    std::string key(const std::string& uploadId) const;
    std::string orderPrefix() const;
    std::string sentKey(const std::string& uploadId) const;

    const Resolved& opts_;
    KeyValueStore& store_;
    std::function<bool(const std::string&)> erased_;
    mutable std::mutex revisionsMutex_;
    std::map<std::string, int> revisions_;
    /// Per lane: the highest number this instance gave, so the order holds also while the store cannot be read.
    std::mutex givenMutex_;
    std::map<std::string, std::int64_t> given_;
};
}  // namespace krtu::detail
