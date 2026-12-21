#include "FilesUploads.h"
#include "OwnerData.h"

#include <algorithm>

#include "Infrastructure.h"
#include "OwnerKeys.h"

namespace krtu::detail
{
namespace
{
std::string laneId(const PendingUpload& upload)
{
    return Json::array({upload.owner, upload.slot, orNull(upload.device)}).dump();
}

std::string revisionKey(const std::string& slot, const std::optional<std::string>& device)
{
    return slot + std::string(1, '\0') + device.value_or("");
}
}  // namespace

std::string FilesUploads::prefix() const
{
    return "krtu:" + opts_.clientId + ":upload:";
}

std::string FilesUploads::key(const std::string& uploadId) const
{
    return prefix() + uploadId;
}

std::string FilesUploads::sentKey(const std::string& uploadId) const
{
    return "krtu:" + opts_.clientId + ":uploadSent:" + uploadId;
}

std::string FilesUploads::orderPrefix() const
{
    return ownerkeys::clientPrefix(opts_.clientId) + ownerkeys::uploadOrderFamily;
}

std::string FilesUploads::laneName(const PendingUpload& upload) const
{
    return "krtu:" + opts_.clientId + ":uploadLane:" + laneId(upload);
}

SharedLock FilesUploads::lockLane(const PendingUpload& upload)
{
    return NamedLocks::take(laneName(upload), store_);
}

std::int64_t FilesUploads::nextOrder(const PendingUpload& upload)
{
    const auto name = orderPrefix() + laneId(upload);
    auto lock = NamedLocks::take(orderPrefix(), store_);
    const auto stored = getJson(store_, name);
    std::lock_guard<std::mutex> guard(givenMutex_);
    const auto kept = stored && stored->isNumber() ? static_cast<std::int64_t>(stored->asDouble()) : 0;
    const auto next = std::max(kept, given_[name]) + 1;
    given_[name] = next;
    putJson(store_, name, Json(next));
    return next;
}

bool FilesUploads::before(const PendingUpload& a, const PendingUpload& b)
{
    if (a.order && b.order) return *a.order != *b.order ? *a.order < *b.order : a.uploadId < b.uploadId;
    if (a.order || b.order) return !a.order;
    if (a.savedAt != b.savedAt) return a.savedAt < b.savedAt;
    if (a.seq != b.seq) return a.seq < b.seq;
    return a.uploadId < b.uploadId;
}

void FilesUploads::put(const PendingUpload& upload)
{
    putJson(store_, key(upload.uploadId), upload.toJson());
    if (erased_(upload.owner))
    {
        forget(upload.uploadId);
        throw Error("account_deleted", "The account was deleted; the save was dropped.", 401);
    }
}

std::optional<PendingUpload> FilesUploads::get(const std::string& uploadId)
{
    const auto json = getJson(store_, key(uploadId));
    return json ? PendingUpload::fromJson(*json) : std::nullopt;
}

std::vector<PendingUpload> FilesUploads::all()
{
    std::vector<PendingUpload> output;
    for (const auto& name : store_.keys(prefix()))
    {
        const auto json = getJson(store_, name);
        if (auto held = json ? PendingUpload::fromJson(*json) : std::nullopt) output.push_back(std::move(*held));
    }
    return output;
}

std::vector<PendingUpload> FilesUploads::lane(const PendingUpload& upload)
{
    std::vector<PendingUpload> output;
    for (auto& held : all())
        if (held.owner == upload.owner && held.slot == upload.slot && held.device == upload.device) output.push_back(std::move(held));
    std::sort(output.begin(), output.end(), &FilesUploads::before);
    return output;
}

void FilesUploads::forget(const std::string& uploadId)
{
    allOf({[&] { store_.remove(key(uploadId)); }, [&] { store_.remove(sentKey(uploadId)); }});
}

std::set<std::string> FilesUploads::forgetOwner(const std::string& owner)
{
    std::set<std::string> gone;
    std::exception_ptr first;
    try
    {
        eachOf(store_.keys(orderPrefix()), [&](const std::string& name) {
            if (ownerkeys::ownerOfKey(opts_.clientId, name) == owner) store_.remove(name);
        });
    }
    catch (...)
    {
        first = std::current_exception();
    }
    {
        std::lock_guard<std::mutex> guard(givenMutex_);
        for (auto it = given_.begin(); it != given_.end();)
            it = it->first.rfind(orderPrefix() + "[" + Json(owner).dump() + ",", 0) == 0 ? given_.erase(it) : std::next(it);
    }
    for (const auto& upload : all())
    {
        if (upload.owner != owner) continue;
        gone.insert(upload.uploadId);
        try
        {
            forget(upload.uploadId);
        }
        catch (...)
        {
            if (!first) first = std::current_exception();
        }
    }
    if (first) std::rethrow_exception(first);
    return gone;
}

std::optional<std::int64_t> FilesUploads::sentAt(const PendingUpload& upload)
{
    const auto at = getJson(store_, sentKey(upload.uploadId));
    if (at && at->isNumber()) return static_cast<std::int64_t>(at->asDouble());
    if (upload.v2) return std::nullopt;
    return upload.savedAt;
}

void FilesUploads::markSent(const PendingUpload& upload, std::int64_t at)
{
    putJson(store_, sentKey(upload.uploadId), Json(at));
    // The mark carries no owner, so the fence of an erasure does not hold it back: an erased owner's mark is taken away again here.
    if (erased_(upload.owner))
    {
        forget(upload.uploadId);
        throw Error("account_deleted", "The account was deleted; the save was dropped.", 401);
    }
}

void FilesUploads::unmarkSent(const std::string& uploadId)
{
    store_.remove(sentKey(uploadId));
}

std::set<std::string> FilesUploads::idsWithoutOrphans()
{
    std::set<std::string> ids;
    for (const auto& name : store_.keys(prefix()))
    {
        const auto id = name.substr(prefix().size());
        // An upload that cannot be read (not JSON, no id or slot, bytes that are not base64) is dropped with its sent time.
        if (!get(id)) forget(id);
        else ids.insert(id);
    }
    const auto sentPrefix = sentKey("");
    for (const auto& name : store_.keys(sentPrefix))
    {
        if (ids.count(name.substr(sentPrefix.size())) == 0) store_.remove(name);
    }
    return ids;
}

int FilesUploads::revision(const std::string& slot, const std::optional<std::string>& device) const
{
    std::lock_guard<std::mutex> lock(revisionsMutex_);
    const auto found = revisions_.find(revisionKey(slot, device));
    return found == revisions_.end() ? 0 : found->second;
}

void FilesUploads::bumpRevision(const std::string& slot, const std::optional<std::string>& device)
{
    std::lock_guard<std::mutex> lock(revisionsMutex_);
    ++revisions_[revisionKey(slot, device)];
}
}  // namespace krtu::detail
