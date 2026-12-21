#pragma once

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "Api.h"

namespace krtu::detail
{
/// What every part of the ads shares: the SDK's plumbing and the ad networks' bridges. Copied into each part; it holds no state of its own.
class AdsPlumbing
{
public:
    using SessionId = std::function<std::optional<std::string>(bool open)>;

    AdsPlumbing(const Resolved& opts, Api& api, KeyValueStore& store, Identity& identity, SessionId sessionId, std::function<bool()> moduleOn, std::vector<std::shared_ptr<IAdsBridge>> bridges);

    /// What this build can show: each bridge's network with the formats it serves (a bridge that is only an IAdsBridge serves full-screen and rewarded ads); none without a bridge.
    std::vector<AdCapability> capabilities() const;

protected:
    void gate() const;
    /// The bridge of a placement's network; nothing when the placement names none or no bridge serves the network.
    IAdsBridge* bridgeFor(const std::string& network) const;
    std::string sessionId();
    Answer call(const std::string& path, const std::string& method, std::optional<Json> json = std::nullopt, QueryFields query = {});
    /// A request sent again once after a lost answer, with the same body (and so the same request id: the server answers the same call); nothing when no answer came.
    std::optional<Answer> sendOnceMore(const std::string& path, const Json& body);
    /// A successful answer that still withholds the right to show: a replay of an earlier claim whose session ended or whose reward was
    /// settled meanwhile answers 200 with `mayShow` false, and the ad network must not be opened for it.
    static AdResult notShowable(const Answer& answer);
    bool supports(const std::string& network, const std::string& format) const;
    std::string capabilityReport() const;
    /// Why a placement cannot be shown through this build, or nothing: not in the answer, another format, a network or format without a handler (no fill), not available now.
    std::optional<std::string> notShowableReason(const AdsStatus& status, const std::string& placement, const std::string& format) const;

    const Resolved& opts_;
    Api& api_;
    KeyValueStore& store_;
    Identity& identity_;
    SessionId sessionId_;
    std::function<bool()> moduleOn_;
    std::vector<std::shared_ptr<IAdsBridge>> bridges_;
};
}  // namespace krtu::detail
