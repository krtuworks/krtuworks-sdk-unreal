#include "ErasedOwners.h"

#include <algorithm>

#include "KrtuworksCore/Crypto.h"
#include "OwnerKeys.h"

namespace krtu::detail
{
bool ErasedOwners::belongsTo(const std::string& owner, const std::string& key, const std::string& value)
{
    return key.find(owner) != std::string::npos || value.find("\"owner\":\"" + owner + "\"") != std::string::npos;
}

bool ErasedOwners::has(const std::string& owner) const
{
    std::lock_guard<std::mutex> guard(mutex_);
    return erased_.count(owner) > 0;
}

std::string ErasedOwners::markOf(const std::string& owner) const
{
    return ownerkeys::erasedPrefix(clientId_) + toHex(sha256(owner));
}

void ErasedOwners::onLearned(std::function<void(const std::string&)> told)
{
    std::lock_guard<std::mutex> guard(mutex_);
    learned_ = std::move(told);
}

bool ErasedOwners::marked(const std::string& owner)
{
    try
    {
        if (!inner_->get(markOf(owner))) return false;
    }
    catch (...)
    {
        return false;
    }
    std::function<void(const std::string&)> told;
    {
        std::lock_guard<std::mutex> guard(mutex_);
        if (!erased_.insert(owner).second) return true;
        told = learned_;
    }
    told(owner);
    return true;
}

void ErasedOwners::sweep()
{
    const auto markPrefix = ownerkeys::erasedPrefix(clientId_);
    std::set<std::string> marks;
    for (const auto& key : inner_->keys(markPrefix)) marks.insert(key.substr(markPrefix.size()));
    if (marks.empty()) return;
    for (const auto& key : inner_->keys(ownerkeys::clientPrefix(clientId_)))
    {
        auto owner = ownerkeys::ownerOfKey(clientId_, key);
        if (!owner && ownerkeys::ownedByRecord(clientId_, key))
        {
            const auto value = inner_->get(key);
            owner = ownerkeys::ownerOfWrite(clientId_, key, value.value_or(""));
        }
        if (owner && marks.count(toHex(sha256(*owner))) > 0) inner_->remove(key);
    }
    ownerkeys::removeFromSharedRecords(*inner_, clientId_, [&marks](const std::string& owner) { return marks.count(toHex(sha256(owner))) > 0; });
}

bool ErasedOwners::fence(const std::string& owner)
{
    bool written = false;
    if (inner_)
    {
        try
        {
            inner_->set(markOf(owner), "1");
            written = inner_->get(markOf(owner)).has_value();
        }
        catch (...)
        {
            // The store refused: the answer stays false.
        }
    }
    std::unique_lock<std::mutex> lock(mutex_);
    erased_.insert(owner);
    ended_.wait(lock, [&] {
        return std::none_of(writing_.begin(), writing_.end(), [&](const Writing* w) { return belongsTo(owner, w->key, w->value); });
    });
    return written;
}

/// The store the SDK works on: writes of an erased owner are dropped, the others go through.
class GuardedStore : public KeyValueStore
{
public:
    GuardedStore(ErasedOwners& fence, std::shared_ptr<KeyValueStore> inner) : fence_(fence), inner_(std::move(inner)) {}

    std::optional<std::string> get(const std::string& key) override { return inner_->get(key); }
    void remove(const std::string& key) override { inner_->remove(key); }
    std::vector<std::string> keys(const std::string& prefix) override { return inner_->keys(prefix); }
    std::shared_ptr<ProcessScope> processScope() override { return inner_->processScope(); }

    void set(const std::string& key, const std::string& value) override
    {
        if (!write(key, value)) return;
        const auto owner = ownerkeys::ownerOfWrite(fence_.clientId_, key, value);
        if (owner && fence_.marked(*owner)) inner_->remove(key);
    }

private:
    /// The write itself, counted as under way until it has ended; false when the owner is erased and nothing was written.
    bool write(const std::string& key, const std::string& value)
    {
        ErasedOwners::Writing writing{key, value};
        {
            std::lock_guard<std::mutex> guard(fence_.mutex_);
            for (const auto& owner : fence_.erased_)
                if (ErasedOwners::belongsTo(owner, key, value)) return false;
            fence_.writing_.insert(&writing);
        }
        struct Done
        {
            ErasedOwners& fence;
            ErasedOwners::Writing& writing;
            ~Done()
            {
                {
                    std::lock_guard<std::mutex> guard(fence.mutex_);
                    fence.writing_.erase(&writing);
                }
                fence.ended_.notify_all();
            }
        } done{fence_, writing};
        inner_->set(key, value);
        return true;
    }

    ErasedOwners& fence_;
    std::shared_ptr<KeyValueStore> inner_;
};

std::shared_ptr<KeyValueStore> ErasedOwners::guard(std::shared_ptr<KeyValueStore> inner, const std::string& clientId)
{
    clientId_ = clientId;
    inner_ = inner;
    return std::make_shared<GuardedStore>(*this, std::move(inner));
}
}  // namespace krtu::detail
