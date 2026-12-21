#include "DeviceLinkSignIn.h"

#include <algorithm>
#include <stdexcept>

namespace krtu::detail
{
DeviceLinkSignIn::DeviceLinkSignIn(const Resolved& opts, IdentityState& state, TokenEndpoint& endpoint) : opts_(opts), state_(state), endpoint_(endpoint)
{
}

DeviceLink DeviceLinkSignIn::start(const std::optional<std::string>& deviceName)
{
    if (!opts_.deviceClientId) throw std::logic_error("krtuworks-config.json names no device client for this environment");
    // Starting a link is a sign-in the player starts: from here a guest being made is not used (before any wait, as in the browser sign-in).
    state_.startIntent();
    const auto answer = endpoint_.post({{"scope", std::string(Resolved::playerScope)}, {"device_name", deviceName}}, "/v1/device/authorize", opts_.deviceClientId);
    if (answer.status != 200) throw wire::errorOf(answer);
    const auto& j = answer.body();
    DeviceLink link;
    link.deviceCode = j.getString("device_code").value_or("");
    link.userCode = j.getString("user_code").value_or("");
    link.verificationUri = j.getString("verification_uri").value_or("");
    link.verificationUriComplete = j.getString("verification_uri_complete").value_or(link.verificationUri);
    link.expiresIn = static_cast<int>(j.getInt("expires_in").value_or(600));
    link.interval = static_cast<int>(j.getInt("interval").value_or(5));
    if (link.deviceCode.empty() || link.userCode.empty()) throw Error("invalid_response", "The device answer carries no code.");
    // A sign-out or another sign-in after this ends it.
    auto lock = state_.lockIdentity();
    auto current = state_.meta();
    ++current.epoch;
    state_.saveMeta(current);
    link.epoch = current.epoch;
    return link;
}

Player DeviceLinkSignIn::finish(const DeviceLink& link, const CancelToken& cancel)
{
    int interval = (std::max)(1, link.interval);
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(link.expiresIn);
    while (std::chrono::steady_clock::now() < deadline)
    {
        opts_.delay(std::chrono::milliseconds(static_cast<std::int64_t>(interval) * 1000), cancel);
        const auto answer = endpoint_.post({{"grant_type", std::string(deviceCodeGrant)}, {"device_code", link.deviceCode}}, "/v1/device/token", opts_.deviceClientId);
        if (answer.status == 200)
        {
            Player made;
            {
                auto lock = state_.lockIdentity();
                auto current = state_.meta();
                if (current.epoch != link.epoch) throw Error("context_changed", "Another sign-in started or the player signed out after this one; this one was not used.");
                const auto before = state_.loadTokens();
                const auto next = endpoint_.tokensFrom(answer, "account", before, "device");
                // The tokens come first (the code is spent): a record the store refuses is owed.
                state_.adopt(next);
                state_.saveSignInRecord(current);
                made = IdentityState::playerOf(next);
            }
            state_.emit(IdentityChange{"signed_in", made, false, false, std::nullopt, std::nullopt, std::nullopt});
            return made;
        }
        const auto err = wire::errorOf(answer);
        if (err.code() == "authorization_pending") continue;
        if (err.code() == "slow_down")
        {
            interval += 5;
            continue;
        }
        throw err;
    }
    throw Error("expired_token", "The code expired before it was approved.", 400);
}
}  // namespace krtu::detail
