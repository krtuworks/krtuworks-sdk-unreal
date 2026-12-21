#pragma once

#include <chrono>
#include <functional>
#include <mutex>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include "EconomyCalls.h"
#include "EconomyRecords.h"

namespace krtu::detail
{
/// The real-money purchase on Steam with the overlay's approval, and the reads of the purchases. A purchase is one flow per player
/// on this device (`flowingMutex_` guards the players whose flow runs and is a leaf); the device's record of it lives from its start
/// to its end, so a launch can find it.
class EconomyPurchases
{
public:
    using SessionId = std::function<std::optional<std::string>(bool open)>;

    EconomyPurchases(const Resolved& opts, const CancelToken& stop, const EconomyCalls& calls, EconomyRecords& records, SessionId sessionId,
        std::function<bool(const std::string& module)> moduleOn, PlatformPurchases* platform, std::function<EconomyInventory()> readInventory);

    Purchase byId(const std::string& id);
    std::vector<Purchase> latest(int limit);
    Purchase startFor(const std::string& productKey, const std::string& offerId, const std::string& requestId, const std::optional<std::string>& language);
    Purchase sendAuthorization(const std::string& purchaseId, const std::string& steamOrderId, bool authorized);
    Purchase syncFor(const std::string& purchaseId);
    Purchase cancelFor(const std::string& purchaseId);
    PurchaseResult flowOf(const std::string& productKey, const std::string& offerId, const std::optional<std::string>& language);

    /// The player's purchases (the one `requestId` named, when given), for the sign-in `turn`.
    std::vector<Purchase> list(const std::string& owner, std::optional<int> turn, std::optional<int> limit, const std::optional<std::string>& requestId);
    Purchase sync(const std::string& owner, std::optional<int> turn, const std::string& purchaseId);

    /// How long the Steam overlay's answer is waited for, and how a processing purchase is followed.
    std::chrono::milliseconds authorizationWait{600000};
    std::chrono::milliseconds pollEvery{2000};
    std::chrono::milliseconds pollFor{60000};

private:
    void gate() const;
    Purchase start(const std::string& owner, std::optional<int> turn, const std::string& productKey, const std::string& offerId, const std::string& requestId,
        const std::optional<std::string>& language);
    Purchase cancel(const std::string& owner, std::optional<int> turn, const std::string& purchaseId);
    PurchaseResult run(const std::string& owner, int turn, const std::string& productKey, const std::string& offerId, const std::optional<std::string>& language);
    /// Opens the purchase (the same request id finds it when the answer was lost): nothing when it cannot be told yet.
    std::optional<Purchase> open(const std::string& owner, int turn, const std::string& requestId, const std::string& productKey, const std::string& offerId,
        const std::optional<std::string>& language, bool& askSteam);
    /// The purchase after the overlay's answer, followed while the server still processes it.
    PurchaseResult await(const std::string& owner, int turn, const std::string& requestId, Purchase purchase);
    std::optional<Purchase> sendAuthorizationOnceMore(const std::string& owner, int turn, const Purchase& purchase, bool authorized);
    PurchaseResult finish(const std::string& owner, const std::string& requestId, const Purchase& purchase);
    bool claimFlow(const std::string& owner);
    void releaseFlow(const std::string& owner);

    const Resolved& opts_;
    CancelToken stop_;
    const EconomyCalls& calls_;
    EconomyRecords& records_;
    SessionId sessionId_;
    std::function<bool(const std::string&)> moduleOn_;
    PlatformPurchases* platform_;
    std::function<EconomyInventory()> readInventory_;
    std::mutex flowingMutex_;
    std::set<std::string> flowing_;
};
}  // namespace krtu::detail
