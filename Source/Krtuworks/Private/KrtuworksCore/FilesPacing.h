#pragma once

#include <cstdint>
#include <map>
#include <mutex>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace krtu::detail
{
/// When a lane's next save goes: a SETTINGS slot is written at most every 30 seconds (the newest content waits for its turn), and a save a
/// refusal held back goes after its wait. Time is the steady clock. `mutex_` guards both maps and is a leaf.
class FilesPacing
{
public:
    /// A save waiting for its lane's turn.
    struct Scheduled
    {
        std::string uploadId;
        /// On the steady clock.
        std::int64_t dueMs = 0;
        /// A settings save waiting for its slot's turn (it may go early when the app pauses); otherwise a retry after a
        /// refusal, which keeps the server's wait.
        bool coalesced = false;
    };

    /// A SETTINGS slot is written at most this often.
    static constexpr std::int64_t settingsGapMs = 30000;

    /// A settings save of `lane`: false when it goes now (and the lane's turn is taken), true when it came too soon and waits.
    bool holdSettings(const std::string& lane, const std::string& uploadId);
    /// The lane's turn is taken now (a scheduled save goes).
    void markSent(const std::string& lane);
    /// A retry never takes the place of a newer save that waits already (unless `replace`).
    void schedule(const std::string& lane, const std::string& uploadId, std::int64_t afterMs, bool replace, bool coalesced = false);
    bool anyDue();
    /// The saves whose turn has come (with `all`, every settings save that waits too); they leave the schedule.
    std::vector<std::pair<std::string, Scheduled>> takeDue(bool all);
    /// The saves of `uploadIds` are gone.
    void forget(const std::set<std::string>& uploadIds);

private:
    std::mutex mutex_;
    std::map<std::string, std::int64_t> lastSettingsAt_;
    std::map<std::string, Scheduled> scheduled_;
};

/// The steady clock in milliseconds.
std::int64_t steadyNowMs();
}  // namespace krtu::detail
