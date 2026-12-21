#include "StudioServerDeviceKey.h"

#include "KrtuworksCore/Crypto.h"
#include "KrtuworksCore/P256.h"

namespace krtu
{
Json StudioDeviceProof::toJson() const
{
    return Json::object({{"challenge", challenge}, {"publicKey", Json::object({{"kty", "EC"}, {"crv", "P-256"}, {"x", x}, {"y", y}})}, {"signature", signature}});
}
}  // namespace krtu

namespace krtu::detail
{
namespace
{
bool challengeChar(char c)
{
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '.' || c == '_' || c == '~' || c == '-';
}
}  // namespace

StudioServerDeviceKey::StudioServerDeviceKey(const Resolved& opts, KeyValueStore& secrets) : opts_(opts), secrets_(secrets)
{
}

std::string StudioServerDeviceKey::storageName() const
{
    return "krtu:" + opts_.clientId + ":serverDeviceKey";
}

std::optional<DeviceKey> StudioServerDeviceKey::stored()
{
    const auto json = getJson(secrets_, storageName());
    return json ? DeviceKey::fromJson(*json) : std::nullopt;
}

DeviceKey StudioServerDeviceKey::held()
{
    if (const auto key = stored()) return *key;
    // Made and stored under one section: another copy of the game on the same store may be making its own at the same time, and whoever comes second reads
    // the first one's.
    const auto section = NamedLocks::take(storageName() + ":lock", secrets_.processScope());
    if (const auto key = stored()) return *key;
    const auto made = DeviceKey::create();
    putJson(secrets_, storageName(), made.toJson());
    return made;
}

std::string StudioServerDeviceKey::deviceId()
{
    return held().thumbprint;
}

StudioDeviceProof StudioServerDeviceKey::proof(const std::string& challenge)
{
    if (challenge.empty() || challenge.size() > maxChallengeLength)
        throw Error("invalid_request", "The challenge is 1 to " + std::to_string(maxChallengeLength) + " characters.");
    for (const char c : challenge)
        if (!challengeChar(c)) throw Error("invalid_request", "The challenge holds a character outside A-Z a-z 0-9 . _ ~ -.");
    const auto key = held();
    StudioDeviceProof made;
    made.challenge = challenge;
    made.x = key.x;
    made.y = key.y;
    made.signature = base64Url(p256::sign(fromBase64Url(key.d), std::string(proofPrefix) + challenge));
    return made;
}
}  // namespace krtu::detail
