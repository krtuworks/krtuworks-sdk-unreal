#pragma once

#include <optional>
#include <string>

#include "KrtuworksCore/Export.h"
#include "KrtuworksCore/Json.h"

namespace krtu
{
/// Whether the player mirrors (stats, achievements) with the platform account the session proved: ACTIVE
/// (mirrored), PENDING_CONSENT (a second Steam account: ask the player, then Client::answerPlatformConsent),
/// REFUSED (the player said no), LIMIT (a third account; a game mirrors with two at most), MISMATCH (another
/// Krtuworks ID mirrors with it here).
struct KRTU_API PlatformLink
{
    std::string platform;
    /// The player's own platform account (SteamID) the session proved.
    std::string platformAccountId;
    std::string state;
};

struct KRTU_API SessionInfo
{
    std::string id;
    /// The player the session is for.
    std::string owner;
    std::string startedAt;
    /// The platform account (Steam) the session proved and whether this player mirrors with it; empty when none was proved.
    std::optional<PlatformLink> platformLink;
};
}  // namespace krtu
