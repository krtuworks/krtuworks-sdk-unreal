#include "EconomyItems.h"

#include <chrono>
#include <stdexcept>

#include "EconomyParse.h"

namespace krtu::detail
{
using eco::text;

EconomyItems::EconomyItems(const Resolved& opts, const CancelToken& stop, const EconomyCalls& calls, EconomyCopy& copy, EconomyFlights& flights,
    std::function<EconomyInventory()> readInventory)
    : opts_(opts), stop_(stop), calls_(calls), copy_(copy), flights_(flights), readInventory_(std::move(readInventory))
{
}

ItemBuyResult EconomyItems::buy(const std::string& itemKey, std::optional<int> qty)
{
    if (qty && *qty < 1) throw std::invalid_argument("buyItem: qty is a whole number of 1 or more");
    Json body = Json::object({{"requestId", uuidV7()}});
    if (qty) body["qty"] = *qty;
    const auto raw = trade("/v1/me/economy/items/" + urlEncode(itemKey) + "/buy", body);
    ItemBuyResult result;
    result.item = text(raw["item"]);
    result.qty = eco::whole(raw["qty"]);
    if (raw["wallet"].isObject()) result.wallet = eco::walletOf(raw["wallet"]);
    result.count = eco::wholeLong(raw["count"]);
    result.replayed = eco::yes(raw["replayed"]);
    return result;
}

ItemConsumeResult EconomyItems::consume(const std::string& itemKey, int qty)
{
    if (qty < 1) throw std::invalid_argument("consume: qty is a whole number of 1 or more");
    const auto raw = trade("/v1/me/economy/items/" + urlEncode(itemKey) + "/consume", Json::object({{"qty", qty}, {"requestId", uuidV7()}}));
    ItemConsumeResult result;
    result.item = text(raw["item"]);
    result.consumed = eco::whole(raw["consumed"]);
    result.count = eco::wholeLong(raw["count"]);
    result.replayed = eco::yes(raw["replayed"]);
    return result;
}

Json EconomyItems::trade(const std::string& path, const Json& body)
{
    const auto owner = calls_.player();
    for (std::size_t sent = 1;; ++sent)
    {
        const auto seq = flights_.begin(owner);
        std::optional<Answer> answer;
        try
        {
            answer = calls_.call(owner, std::nullopt, path, "POST", body);
        }
        catch (const Error& err)
        {
            const bool reached = EconomyCalls::mayHaveReachedServer(err);
            flights_.finish(owner, seq, reached);
            if (!reached || sent > retryWaitsMs.size())
            {
                if (reached) copy_.markResync(owner);
                throw;
            }
        }
        catch (...)
        {
            // Not an answer of the server (the call was cut short on this side): nothing says the write was not committed.
            flights_.finish(owner, seq, true);
            copy_.markResync(owner);
            throw;
        }
        if (answer)
        {
            flights_.finish(owner, seq, true);
            if (copy_.kept(owner))
            {
                copy_.markResync(owner);
                if (calls_.isPlaying(owner)) quietly([this] { readInventory_(); });
            }
            return answer->body();
        }
        opts_.delay(std::chrono::milliseconds(retryWaitsMs[sent - 1]), stop_);
    }
}
}  // namespace krtu::detail
