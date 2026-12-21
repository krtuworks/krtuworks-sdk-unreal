#pragma once

#include <functional>
#include <string>

#include "MobileAdsPlumbing.h"

namespace krtu::detail
{
/// The player's ad state as the server tells it: what each placement offers now, and the state of one rewarded ticket.
class AdsModel : public AdsPlumbing
{
public:
    /// `statusSeen` is told every status the server answered (the banners on screen are checked against it).
    AdsModel(const AdsPlumbing& plumbing, std::function<void(const AdsStatus&)> statusSeen);

    AdsStatus status();
    /// `GET /v1/me/ads/rewarded/{ticketId}`: the state of one of the player's tickets.
    AdTicket ticket(const std::string& ticketId);

private:
    std::function<void(const AdsStatus&)> statusSeen_;
};
}  // namespace krtu::detail
