#pragma once

#include <optional>
#include <string>
#include <vector>

#include "KrtuworksCore/Export.h"
#include "KrtuworksCore/FilesTypes.h"
#include "KrtuworksCore/Json.h"

namespace krtu
{
enum class PlayerKind
{
    Guest,
    Account
};

struct KRTU_API Player
{
    PlayerKind kind = PlayerKind::Guest;
    /// The id this app knows the player by: the same on every device, never the Krtuworks ID itself.
    std::string subject;
    std::optional<std::string> username;
    std::optional<std::string> picture;
};

/// signed_in · guest · signed_out · merged · deletion_pending · sanctioned · merging (the server is merging the
/// player's account: calls wait, told once) · merging_ended (the first call that went through after it, told once).
/// `signed_out` carries `reason` `account_deleted` when the server said the account is gone.
struct KRTU_API IdentityChange
{
    std::string type;
    std::optional<Player> player;
    bool promoted = false;
    bool created = false;
    std::optional<std::string> reason;
    std::optional<std::string> previousSubject;
    std::optional<std::string> mergedInto;
};

/// A console's sign-in: show userCode and verificationUri (or a QR of the complete one).
struct KRTU_API DeviceLink
{
    std::string userCode;
    std::string verificationUri;
    std::string verificationUriComplete;
    int expiresIn = 600;
    int interval = 5;
    std::string deviceCode;
    /// The epoch this sign-in started from: a sign-out or another sign-in after it ends this one with `context_changed`.
    std::int64_t epoch = 0;
};

struct KRTU_API MergeSettlement
{
    std::string previousSubject;
    /// Saves the merged account left waiting on this device: the player chooses (adoptWaitingSave / discardWaitingSave).
    std::vector<WaitingSave> waitingSaves;
};
}  // namespace krtu
