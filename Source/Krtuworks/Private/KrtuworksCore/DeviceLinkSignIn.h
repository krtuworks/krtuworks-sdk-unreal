#pragma once

#include <optional>
#include <string>

#include "IdentityState.h"
#include "TokenEndpoint.h"

namespace krtu::detail
{
/// A console's sign-in: the device flow (RFC 8628) through the broker. No state of its own; the epoch is bumped when the link starts (the link
/// carries it) and checked, with the tokens written, under the identity's named lock.
class DeviceLinkSignIn
{
public:
    static constexpr const char* deviceCodeGrant = "urn:ietf:params:oauth:grant-type:device_code";

    DeviceLinkSignIn(const Resolved& opts, IdentityState& state, TokenEndpoint& endpoint);

    DeviceLink start(const std::optional<std::string>& deviceName);
    /// Waits for the player to approve the code on another device (RFC 8628 polling, slow_down respected).
    Player finish(const DeviceLink& link, const CancelToken& cancel);

private:
    const Resolved& opts_;
    IdentityState& state_;
    TokenEndpoint& endpoint_;
};
}  // namespace krtu::detail
