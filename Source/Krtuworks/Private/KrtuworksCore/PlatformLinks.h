#pragma once

#include <string>
#include <vector>

#include "Sessions.h"

namespace krtu::detail
{
/// The platform accounts linked to the player's Krtuworks ID, and the player's answers about them. Each answer is made
/// for the open session (the platform account is the one the session proved). No state and no lock of its own.
class PlatformLinks
{
public:
    PlatformLinks(Api& api, SessionKeeper& sessions);

    /// The open session's platform account as the server last said (nothing without one).
    std::optional<PlatformLink> current() const;
    std::vector<PlatformLink> list();
    PlatformLink answerConsent(const std::string& provider, const std::string& platformAccountId, bool allow);
    bool remove(const std::string& provider, const std::string& platformAccountId);

private:
    std::string openSessionId();

    Api& api_;
    SessionKeeper& sessions_;
};
}  // namespace krtu::detail
