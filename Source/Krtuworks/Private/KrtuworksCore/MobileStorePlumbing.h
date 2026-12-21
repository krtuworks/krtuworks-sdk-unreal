#pragma once

#include <functional>
#include <memory>
#include <optional>
#include <string>

#include "Api.h"

namespace krtu::detail
{
/// What every part of the store purchase shares: the SDK's plumbing, the phone's store bridge, and the server calls made for one player's turn. Copied into each part; it holds no state of its own.
class MobileStorePlumbing
{
public:
    using SessionId = std::function<std::optional<std::string>(bool open)>;

    MobileStorePlumbing(const Resolved& opts, Api& api, KeyValueStore& store, Identity& identity, SessionId sessionId,
        std::function<bool(const std::string& module)> moduleOn, std::shared_ptr<IMobileStoreBridge> bridge, std::function<void()> granted,
        const CancelToken& stop);

    /// A game with a store bridge: the store sells, whatever the platform's name.
    bool active() const;
    /// Throws `platform_not_supported` unless active().
    void gate() const;

protected:
    struct Settled
    {
        Purchase purchase;
        std::optional<std::string> grantId;
        /// The server says the transaction's outcome is recorded for good: the App Store transaction is finished even without a grant.
        bool finish = false;
    };

    std::string player() const;
    void stillOwner(const std::string& owner, int turn) const;
    Answer call(const std::string& owner, int turn, const std::string& path, const std::string& method, std::optional<Json> json = std::nullopt);
    void flowGate() const;
    Settled settledOf(const Answer& answer) const;
    Purchase fetch(const std::string& owner, int turn, const std::string& purchaseId);
    Settled syncOnce(const std::string& owner, int turn, const std::string& purchaseId);

    const Resolved& opts_;
    Api& api_;
    KeyValueStore& store_;
    Identity& identity_;
    SessionId sessionId_;
    std::function<bool(const std::string&)> moduleOn_;
    std::shared_ptr<IMobileStoreBridge> bridge_;
    std::function<void()> granted_;
    CancelToken stop_;
};
}  // namespace krtu::detail
