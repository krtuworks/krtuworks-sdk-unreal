#pragma once

#include <atomic>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "ClientHandlers.h"
#include "OwnerData.h"
#include "CloudMirror.h"
#include "LeaderboardReads.h"
#include "PlatformAccount.h"
#include "ProgressApi.h"
#include "RemoteConfig.h"
#include "StatMirror.h"

namespace krtu::detail
{
/// What a game keeps in step with its platform's own records (Steam): achievements both ways, stats, a leaderboard
/// row read in, the cloud saves, and the platform account's own answer (a second account waits for the player). Only
/// while the open session's platform account is mirrored for this player. `synced_` (once per player and launch) is the
/// only state held here and is atomic; the platform mirrors keep their own mutexes. No other lock is taken here, and
/// no call out is made under one.
class PlatformMirror : public OwnerData
{
public:
    void adoptAnonymous(const std::string&) override {}
    void merged(const std::string&, const std::string&) override {}
    void deleted(const std::string& owner) override;

    /// `services` is the platform's services of a game (null otherwise). `statMirror` and `cloudMirror` exist only when the platform holds stats or a cloud.
    PlatformMirror(const Resolved& opts, Api& api, KeyValueStore& store, SessionKeeper& sessions, RemoteConfig& config, PlatformServices* services, std::unique_ptr<StatMirror> statMirror,
                   std::unique_ptr<CloudMirror> cloudMirror, PlatformAccount& account, ProgressQueue& progress, ProgressApi& progressApi, LeaderboardReads& boards, ClientHandlers& handlers,
                   std::function<std::optional<std::string>()> subject, std::function<void()> scheduleFlush);

    /// The session's platform account: mirrored, the achievements line up once per player and launch; waiting for the
    /// player's answer, a third account or another Krtuworks ID's, the game is told. Anything else (refused,
    /// none proved) mirrors nothing, so nothing is sent.
    void settleLink();
    /// The player's answer to a waiting platform account; the achievements line up at once when it is allowed.
    PlatformLink answerConsent(bool allow);
    PlatformSyncResult syncAchievements();
    /// The stats the server just gave values to, set on the platform (the server's value, never an increase).
    void mirrorStats(const std::map<std::string, double>& values);
    /// The stats written to the platform so far are stored there (`now`: even before the usual wait).
    void storeStats(bool now);
    /// The platform's cloud lines up with the mirrored slots (all of them, or one after a save).
    void mirrorFiles(const std::optional<std::string>& slot);
    /// After the player chose: the kept version goes to the platform's cloud too.
    void mirrorAfterChoice(const std::string& slot);
    /// The settings slots a scheduled send just finished are lined up with the platform's cloud.
    void sentSettings(const std::vector<std::string>& slots);
    /// The next player's achievements line up again.
    void forget();

private:
    /// The player's own row of each board that takes the platform's in, read once per board and platform account
    /// and sent as a score from the platform. A read the platform could not answer is tried again next launch. Nothing is ever written to the platform.
    void importScores();
    std::optional<std::pair<std::string, SessionInfo>> cloudContext() const;

    const Resolved& opts_;
    Api& api_;
    KeyValueStore& store_;
    SessionKeeper& sessions_;
    RemoteConfig& config_;
    PlatformServices* services_;
    std::unique_ptr<StatMirror> statMirror_;
    std::unique_ptr<CloudMirror> cloudMirror_;
    PlatformAccount& account_;
    ProgressQueue& progress_;
    ProgressApi& progressApi_;
    LeaderboardReads& boards_;
    ClientHandlers& handlers_;
    std::function<std::optional<std::string>()> subject_;
    std::function<void()> scheduleFlush_;
    std::atomic<bool> synced_{false};
};
}  // namespace krtu::detail
