#pragma once

#include <string>

#include "IdentityModel.h"
#include "KrtuworksCore/StudioServerTypes.h"
#include "KrtuworksCore/Store.h"

namespace krtu::detail
{
/// The device's key for the studio's own server: a P-256 pair made when first asked and kept in the secret store under a name of its own, next to the guest key
/// but not a guest and bound to no account, so it outlives a sign-out, a merge and a deleted account (it belongs to the device). It signs the studio server's
/// challenges and never goes to Krtuworks.
class StudioServerDeviceKey
{
public:
    /// Every challenge is this long at most, and made of these characters (anything else is refused before it is signed).
    static constexpr std::size_t maxChallengeLength = 200;
    static constexpr const char* proofPrefix = "krtuworks-device-proof:";

    StudioServerDeviceKey(const Resolved& opts, KeyValueStore& secrets);

    /// The key's RFC 7638 thumbprint.
    std::string deviceId();
    /// The proof of `challenge`; throws `invalid_request` for a challenge that is empty, too long or has a character outside `A-Za-z0-9._~-`.
    StudioDeviceProof proof(const std::string& challenge);

private:
    /// The stored key, made first when there is none; the making is one section across every process that shares the secret store.
    DeviceKey held();
    std::optional<DeviceKey> stored();
    std::string storageName() const;

    const Resolved& opts_;
    KeyValueStore& secrets_;
};
}  // namespace krtu::detail
