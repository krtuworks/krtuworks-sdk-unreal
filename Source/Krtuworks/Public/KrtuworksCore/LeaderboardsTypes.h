#pragma once

#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <vector>

#include "KrtuworksCore/Export.h"
#include "KrtuworksCore/Json.h"

namespace krtu
{
/// A leaderboard of the app with the player's own standing.
struct KRTU_API LeaderboardView
{
    std::string key;
    std::string name;
    std::optional<std::string> description;
    /// ASC (the smaller score ranks first) or DESC.
    std::string sortOrder;
    /// NUMERIC, TIME_SECONDS or TIME_MILLISECONDS.
    std::string display;
    /// KEEP_BEST or FORCE_UPDATE, when the server tells.
    std::optional<std::string> uploadMethod;
    /// The platform's own row of the player may be brought in as a score.
    bool importFromPlatform = false;
    /// The board's name on each platform (STEAM).
    std::map<std::string, std::string> platformIds;
    /// The player's score, details (the bytes the game kept with it) and rank; nothing while the player has no
    /// score there or is not on the board.
    std::optional<std::int64_t> score;
    std::optional<std::string> details;
    std::optional<std::int64_t> rank;
    /// Rows on the board.
    std::int64_t entries = 0;
    /// On a board that starts over: DAILY, WEEKLY, MONTHLY or SEASON (empty on a board that never does), the season
    /// track, the board that holds every score for good, and the period the board is in now (nothing between two seasons).
    std::string resetKind;
    std::optional<std::string> resetTrack;
    std::string resetAllTimeKey;
    std::optional<std::string> resetPeriod;

    static LeaderboardView fromJson(const Json& json);
};

/// One row of a leaderboard.
struct KRTU_API LeaderboardEntry
{
    /// Competition rank: equal scores share one.
    std::int64_t rank = 0;
    /// The player's pairwise id in this app; nothing when the server gives none.
    std::optional<std::string> subject;
    /// The player's Krtuworks username; nothing when there is none (show "Player").
    std::optional<std::string> name;
    std::int64_t score = 0;
    std::optional<std::string> details;
    std::string updatedAt;
    /// The row is the signed-in player's.
    bool you = false;
    /// Only in a finished period: the player's account was deleted (name and subject are none; show "Deleted player").
    bool deleted = false;

    static LeaderboardEntry fromJson(const Json& json);
};

/// A page of a leaderboard's rows in its order.
struct KRTU_API LeaderboardPage
{
    std::string key;
    /// `global` or `around`.
    std::string scope;
    std::string sortOrder;
    std::string display;
    std::int64_t total = 0;
    std::vector<LeaderboardEntry> entries;
    /// On a board that starts over: how often (empty otherwise), the all-time board, and the period the rows belong to.
    std::string resetKind;
    std::optional<std::string> allTimeKey;
    std::optional<std::string> period;
    /// Only for a finished period: its bounds and how many rows the board held (the first 1000 are kept).
    std::optional<std::string> startsAt;
    std::optional<std::string> endsAt;
    std::optional<std::int64_t> periodEntries;

    static LeaderboardPage fromJson(const Json& json);
};

/// A finished period of a leaderboard that starts over.
struct KRTU_API LeaderboardPeriod
{
    /// The key to pass as `period`: `2026-12-07`, `2026-W50`, `2026-12` or a season's key.
    std::string period;
    std::string startsAt;
    std::string endsAt;
    /// Rows the board held when the period ended, and rows kept (the first 1000).
    std::int64_t entries = 0;
    std::int64_t archived = 0;

    static LeaderboardPeriod fromJson(const Json& json);
};

/// The finished periods of a board, the latest first.
struct KRTU_API LeaderboardPeriods
{
    std::string key;
    /// `NONE` for a board that never starts over (it has no periods).
    std::string resetKind;
    std::optional<std::string> allTimeKey;
    /// The period the board is in now; nothing between two seasons.
    std::optional<std::string> current;
    std::int64_t total = 0;
    std::vector<LeaderboardPeriod> periods;

    static LeaderboardPeriods fromJson(const Json& json);
};
}  // namespace krtu
