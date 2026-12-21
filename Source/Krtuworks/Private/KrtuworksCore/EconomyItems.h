#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>

#include "EconomyCalls.h"
#include "EconomyCopy.h"
#include "EconomyFlights.h"

namespace krtu::detail
{
/// Buying and using up the player's items with currency. Each is one request id for the call; a lost answer is sent again with the
/// same id, so the server acts once. The write counts for the reads in flight as a fill does, and the kept copy is read again once the
/// end is known.
class EconomyItems
{
public:
    /// The waits before each repeat of a buy or a use whose answer was lost; one more send follows each.
    static constexpr std::array<std::int64_t, 3> retryWaitsMs{250, 500, 1000};

    EconomyItems(const Resolved& opts, const CancelToken& stop, const EconomyCalls& calls, EconomyCopy& copy, EconomyFlights& flights,
        std::function<EconomyInventory()> readInventory);

    /// `POST /v1/me/economy/items/{key}/buy`: the player pays the item's price in currency (`qty` 1 or more, default 1; a permanent item is bought once).
    ItemBuyResult buy(const std::string& itemKey, std::optional<int> qty);
    /// `POST /v1/me/economy/items/{key}/consume`: the player uses up `qty` of a consumable item they hold.
    ItemConsumeResult consume(const std::string& itemKey, int qty);

private:
    /// Sends one write until its terminal answer is known: a result, or a refusal (4xx). A failure that may have reached the server sends
    /// the same body, request id included, again after a wait.
    Json trade(const std::string& path, const Json& body);

    const Resolved& opts_;
    CancelToken stop_;
    const EconomyCalls& calls_;
    EconomyCopy& copy_;
    EconomyFlights& flights_;
    std::function<EconomyInventory()> readInventory_;
};
}  // namespace krtu::detail
