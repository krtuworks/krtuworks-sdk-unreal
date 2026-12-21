#include "FilesPacing.h"

#include <algorithm>
#include <chrono>

namespace krtu::detail
{
std::int64_t steadyNowMs()
{
    return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

bool FilesPacing::holdSettings(const std::string& lane, const std::string& uploadId)
{
    const auto now = steadyNowMs();
    std::lock_guard<std::mutex> lock(mutex_);
    const auto last = lastSettingsAt_.find(lane);
    if (last != lastSettingsAt_.end() && now - last->second < settingsGapMs)
    {
        // Kept on the device; the newest content of the slot goes when its turn comes.
        scheduled_[lane] = Scheduled{uploadId, last->second + settingsGapMs, true};
        return true;
    }
    lastSettingsAt_[lane] = now;
    scheduled_.erase(lane);
    return false;
}

void FilesPacing::markSent(const std::string& lane)
{
    std::lock_guard<std::mutex> lock(mutex_);
    lastSettingsAt_[lane] = steadyNowMs();
}

void FilesPacing::schedule(const std::string& lane, const std::string& uploadId, std::int64_t afterMs, bool replace, bool coalesced)
{
    std::lock_guard<std::mutex> lock(mutex_);
    const auto held = scheduled_.find(lane);
    if (held != scheduled_.end() && !replace && held->second.uploadId != uploadId) return;
    scheduled_[lane] = Scheduled{uploadId, steadyNowMs() + afterMs, coalesced};
}

bool FilesPacing::anyDue()
{
    std::lock_guard<std::mutex> lock(mutex_);
    const auto now = steadyNowMs();
    return std::any_of(scheduled_.begin(), scheduled_.end(), [now](const auto& entry) { return entry.second.dueMs <= now; });
}

std::vector<std::pair<std::string, FilesPacing::Scheduled>> FilesPacing::takeDue(bool all)
{
    std::vector<std::pair<std::string, Scheduled>> due;
    std::lock_guard<std::mutex> lock(mutex_);
    const auto now = steadyNowMs();
    for (auto it = scheduled_.begin(); it != scheduled_.end();)
    {
        if ((all && it->second.coalesced) || it->second.dueMs <= now)
        {
            due.push_back(*it);
            it = scheduled_.erase(it);
        }
        else
        {
            ++it;
        }
    }
    return due;
}

void FilesPacing::forget(const std::set<std::string>& uploadIds)
{
    std::lock_guard<std::mutex> lock(mutex_);
    for (auto it = scheduled_.begin(); it != scheduled_.end();)
    {
        if (uploadIds.count(it->second.uploadId) > 0) it = scheduled_.erase(it);
        else ++it;
    }
}
}  // namespace krtu::detail
