#include "OwnerErasure.h"

#include <mutex>

namespace krtu::detail
{
OwnerErasure::OwnerErasure(KeyValueStore& store, const std::string& clientId, std::shared_ptr<ProcessScope> scope, std::function<bool(const std::string&)> fence,
                           const std::vector<OwnerData*>& owners, std::function<std::optional<std::string>()> playing,
                           std::function<bool(const std::string&, bool identityLockHeld)> releaseIdentity)
    : note_(store, clientId, std::move(scope)), owners_(owners), playing_(std::move(playing)), releaseIdentity_(std::move(releaseIdentity)), fence_(std::move(fence))
{
}

bool OwnerErasure::erasePartsLocked(const std::string& subject)
{
    bool left = false;
    for (auto* part : owners_)
    {
        try
        {
            part->deleted(subject);
        }
        catch (...)
        {
            left = true;
        }
    }
    return left;
}

void OwnerErasure::erase(const std::string& subject, bool identityLockHeld)
{
    bool marked = fence_(subject);
    bool noted = false;
    bool left = false;
    {
        std::lock_guard<std::mutex> guard(eraseMutex_);
        noted = note_.settle(subject, true);
        left = erasePartsLocked(subject);
    }
    // The permanent mark is what lets another client's late write be recognised: until it is in the store the erasure is not done, and the note stays so the next launch writes it.
    if (!marked)
    {
        marked = fence_(subject);
        // Another client may have completed a write for the subject while the mark was missing; it recognises itself only once the mark exists, so the parts are cleaned again.
        if (marked)
        {
            std::lock_guard<std::mutex> guard(eraseMutex_);
            if (erasePartsLocked(subject)) left = true;
        }
    }
    if (!marked) left = true;
    if (noted && !left && !releaseIdentity_(subject, identityLockHeld)) left = true;
    std::lock_guard<std::mutex> guard(eraseMutex_);
    if (!left)
    {
        if (noted) note_.settle(subject, false);
    }
    // The store refused the note and parts are left: it may have recovered while the parts were tried.
    else if (!noted) note_.settle(subject, true);
}

void OwnerErasure::finishLeft()
{
    std::vector<std::string> subjects;
    try
    {
        subjects = note_.named();
    }
    catch (...)
    {
        return;
    }
    for (const auto& subject : subjects)
    {
        const auto now = playing_();
        if (!now || *now != subject) erase(subject);
    }
}
}  // namespace krtu::detail
