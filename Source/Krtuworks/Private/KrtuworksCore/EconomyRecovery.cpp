#include "EconomyRecovery.h"

#include <chrono>

#include "EconomyParse.h"

namespace krtu::detail
{
void EconomyRecovery::recover()
{
    const auto owner = calls_.subject();
    if (!owner || !opts_.game() || opts_.traits().sale != PlatformSale::Overlay) return;
    const auto turn = calls_.generation();
    try
    {
        std::set<std::string> settled;
        const auto kept = records_.all(*owner);
        for (const auto& entry : kept.members())
        {
            if (entry.second.isObject()) recoverRecord(*owner, turn, entry.first, entry.second, settled);
            else records_.put(*owner, entry.first, std::nullopt);
        }
        for (const auto& purchase : purchases_.list(*owner, turn, 20, std::nullopt))
            if (purchaseInProgress(purchase.status) && settled.insert(purchase.id).second) purchases_.sync(*owner, turn, purchase.id);
    }
    catch (const Error&)
    {
        // the next launch tries again
    }
    catch (const Cancelled&)
    {
        // shut down
    }
}

void EconomyRecovery::recoverRecord(const std::string& owner, int turn, const std::string& requestId, Json value, std::set<std::string>& settled)
{
    auto purchaseId = value.getString("purchaseId");
    for (std::size_t round = 0; !purchaseId; ++round)
    {
        if (round > 0)
        {
            if (round > searchWaitsMs.size()) return;
            opts_.delay(std::chrono::milliseconds(searchWaitsMs[round - 1]), stop_);
        }
        calls_.stillOwner(owner, turn);
        const auto found = purchases_.list(owner, turn, std::nullopt, requestId);
        if (!found.empty())
        {
            purchaseId = found.front().id;
            records_.update(owner, requestId, [&purchaseId](Json& r) { r["purchaseId"] = *purchaseId; });
            break;
        }
        const auto now = opts_.wallClockMs();
        const auto firstEmpty = value.getInt("firstEmptyAt");
        if (firstEmpty && now >= *firstEmpty && now - *firstEmpty >= emptyForMs)
        {
            records_.put(owner, requestId, std::nullopt);
            return;
        }
        if (!firstEmpty || now < *firstEmpty)
        {
            // The first empty answer, or the clock was set back: the wait starts again from now.
            value["firstEmptyAt"] = now;
            records_.update(owner, requestId, [now](Json& r) { r["firstEmptyAt"] = now; });
        }
    }
    settled.insert(*purchaseId);
    const auto purchase = purchases_.sync(owner, turn, *purchaseId);
    if (!purchaseInProgress(purchase.status)) records_.put(owner, requestId, std::nullopt);
}
}  // namespace krtu::detail
