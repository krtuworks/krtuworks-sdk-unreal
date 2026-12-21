#pragma once

#include <string>
#include <vector>

#include "Api.h"

namespace krtu::detail
{
/// The player's own server-side records that need no queue: the status, the profile card, and a report of another
/// player's avatar. No state and no lock.
class ProfileApi
{
public:
    ProfileApi(const Resolved& opts, Api& api);

    Json status();
    PlayerProfile profile();
    PlayerProfile update(const Json& fields);
    static const std::vector<std::string>& avatarReportReasons();
    /// Reports a player's avatar; true when the server already had a report from this player.
    bool reportAvatar(const std::string& subject, const std::string& reason, const std::string& note);

private:
    const Resolved& opts_;
    Api& api_;
};
}  // namespace krtu::detail
