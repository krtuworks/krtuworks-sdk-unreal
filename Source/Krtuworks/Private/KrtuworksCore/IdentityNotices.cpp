#include "IdentityNotices.h"

namespace krtu::detail
{
IdentitySection::IdentitySection(IdentityNotices& owner, SharedLock inner) : owner_(&owner), inner_(std::move(inner))
{
    owner_->begin();
}

IdentitySection::IdentitySection(IdentitySection&& other) noexcept : owner_(other.owner_), inner_(std::move(other.inner_))
{
    other.owner_ = nullptr;
}

IdentitySection::~IdentitySection()
{
    if (!owner_) return;
    inner_.reset();
    owner_->end();
}

void IdentityNotices::tell(const IdentityChange& change)
{
    post([this, change] { listeners_.emit(change); });
}

void IdentityNotices::tellDeleted(const std::string& subject)
{
    post([this, subject] { listeners_.tellDeleted(subject); });
}

void IdentityNotices::post(std::function<void()> deliver)
{
    {
        std::lock_guard<std::mutex> lock(mutex_);
        queue_.push_back(std::move(deliver));
        ++told_;
    }
    drain();
}

void IdentityNotices::begin()
{
    std::lock_guard<std::mutex> lock(mutex_);
    ++sections_;
}

void IdentityNotices::end()
{
    {
        std::lock_guard<std::mutex> lock(mutex_);
        --sections_;
    }
    drain();
}

void IdentityNotices::drain()
{
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (sections_ > 0 || draining_) return;
        draining_ = true;
        drainer_ = std::this_thread::get_id();
    }
    for (;;)
    {
        std::function<void()> next;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            if (queue_.empty() || sections_ > 0)
            {
                draining_ = false;
                drainer_ = std::thread::id();
                return;
            }
            next = std::move(queue_.front());
            queue_.pop_front();
        }
        try
        {
            next();
        }
        catch (...)
        {
            // A listener's failure is the app's.
        }
        {
            std::lock_guard<std::mutex> lock(mutex_);
            ++delivered_;
        }
        heard_.notify_all();
    }
}

std::uint64_t IdentityNotices::toldSoFar()
{
    std::lock_guard<std::mutex> lock(mutex_);
    return told_;
}

void IdentityNotices::waitHeard()
{
    std::unique_lock<std::mutex> lock(mutex_);
    if (draining_ && drainer_ == std::this_thread::get_id()) return;
    const auto target = told_;
    heard_.wait(lock, [this, target] { return delivered_ >= target; });
}
}  // namespace krtu::detail
