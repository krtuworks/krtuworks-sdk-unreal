#pragma once

#include "KrtuworksCore/Export.h"

#include <functional>
#include <optional>
#include <string>
#include <vector>

// The table of platforms: one row per platform, added by the platform's own module. The core reads the traits of a row and
// never a platform's name.

namespace krtu
{
/// What kind of device a platform is.
enum class PlatformKind
{
    Desktop,
    Phone,
    Console,
    Web,
};

/// How a player of the platform signs in with Krtuworks ID: the system browser and a loopback return, the platform's authentication
/// session, a code shown on another device, or the page the game runs in.
enum class PlatformSignIn
{
    Browser,
    App,
    DeviceCode,
    Page,
};

/// How the platform sells: not at all, through its own overlay that approves an order (PlatformPurchases), or through a store bridge
/// (IMobileStoreBridge).
enum class PlatformSale
{
    None,
    Overlay,
    Store,
};

/// The ticket a platform gives to prove who is playing, and the words the server uses about it.
struct KRTU_API PlatformTicket
{
    /// The token endpoint's grant type that takes the ticket.
    std::string grantType;
    /// The member of a session's platform proof that carries the ticket.
    std::string proofField;
    /// The error code for the platform being out of reach: the SDK raises it when the platform gave no ticket, and the server answers it
    /// when it could not open an order with the platform.
    std::string unavailableCode;
    /// The server's answer when the app has no setup for the ticket: the guest then plays with the device key.
    std::string notConfiguredCode;
    /// The platform as a player reads it, for messages.
    std::string label;
};

/// What the SDK reads from a platform's name: every decision about a platform asks one of these fields, never the name.
struct KRTU_API PlatformDescriptor
{
    /// The platform's name as the server knows it (`STEAM`, `IOS`).
    std::string name;
    PlatformKind kind = PlatformKind::Desktop;
    PlatformSignIn signIn = PlatformSignIn::Browser;
    /// The ticket the platform gives; nothing when it gives none.
    std::optional<PlatformTicket> ticket;
    PlatformSale sale = PlatformSale::None;
    /// The server reads the player's licences (the game and its DLCs) from the platform.
    bool licences = false;
    /// The platform proves the player by its attestation of a genuine copy on a genuine device (an IDeviceProofBridge), not by a licence ticket.
    bool deviceProof = false;
    /// The platform needs its module's services (PlatformServices) next to the SDK; the validator reports them missing.
    bool needsServices = false;
};

namespace Platforms
{
/// Adds a platform; a second row of the same name replaces the first. Calling the result takes the row out again.
KRTU_API std::function<void()> add(PlatformDescriptor descriptor);
/// The row of a platform, or nothing for one nobody registered.
KRTU_API std::optional<PlatformDescriptor> find(const std::string& name);
/// The names of every registered platform, in registration order.
KRTU_API std::vector<std::string> names();
/// The traits of a platform: its row, or the traits of an unknown platform (reported as itself, nothing switched on).
KRTU_API PlatformDescriptor traits(const std::string& name);
}  // namespace Platforms
}  // namespace krtu
