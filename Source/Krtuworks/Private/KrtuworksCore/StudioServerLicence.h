#pragma once

#include <memory>

#include "Api.h"
#include "Infrastructure.h"
#include "KrtuworksCore/Mobile.h"
#include "KrtuworksCore/Options.h"
#include "KrtuworksCore/StudioServerTypes.h"

namespace krtu::detail
{
/// The proof the studio's own server passes on so the platform proves the player plays where they say. A platform whose table row has a
/// ticket gives a fresh, single-use ticket its services make for the licence identity, under the member the row names; a platform whose row
/// proves by device asks the server for a one-time challenge and has the device proof bridge bind the platform's attestation to it. The
/// core never reads a platform's name.
class StudioServerLicence
{
public:
    /// The identity a licence ticket is made for (the studio server hands the proof to Krtuworks, which checks it against this).
    static constexpr const char* identity = "krtuworks-licence";

    /// `services` is null where the platform's module is not there, `deviceProof` where the game gave no device proof bridge.
    StudioServerLicence(const Resolved& opts, PlatformServices* services, Api& api, std::shared_ptr<IDeviceProofBridge> deviceProof);

    /// Throws `licence_proof_unavailable` when the platform gives no proof (no ticket and no device proof, or its services or bridge are not there).
    StudioLicenceProof proof();

private:
    StudioLicenceProof ticketProof(const PlatformTicket& row);
    StudioLicenceProof deviceProof();

    const Resolved& opts_;
    PlatformServices* services_;
    Api& api_;
    std::shared_ptr<IDeviceProofBridge> deviceProof_;
};
}  // namespace krtu::detail
