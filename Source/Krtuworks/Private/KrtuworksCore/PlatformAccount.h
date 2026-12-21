#pragma once

#include <map>
#include <optional>
#include <string>

#include "Sessions.h"
#include "StatMirror.h"

namespace krtu::detail
{
/// The platform account the open session proved, as far as the client mirrors with it: whether the platform may be
/// written to, and the platform's ids for the app's achievements and stats (kept in the store by the last progress read).
/// No state in memory and no lock of its own.
class PlatformAccount
{
public:
    PlatformAccount(const Resolved& opts, KeyValueStore& store, SessionKeeper& sessions);

    /// The session proved a platform account this player mirrors with: the platform may be written to.
    bool mirroring() const;
    /// Keeps the platform's ids for the achievements and stats of a progress read.
    void learn(const ProgressView& view);
    /// The platform's id of an achievement, once a progress read has told it.
    std::optional<std::string> achievementId(const std::string& key);
    /// The stats' platform ids kept by the last progress read (stat key to id and type); nothing before the first.
    std::optional<std::map<std::string, StatPlatformId>> statIds();

private:
    std::string achievementsKey() const;
    std::string statsKey() const;

    const Resolved& opts_;
    KeyValueStore& store_;
    SessionKeeper& sessions_;
};
}  // namespace krtu::detail
