#include "EconomyChanges.h"

#include "EconomyParse.h"

namespace krtu::detail
{
void EconomyChanges::setHandler(Handler handler)
{
    std::lock_guard<std::mutex> lock(handlerMutex_);
    changed_ = std::move(handler);
}

void EconomyChanges::hear(const std::string& owner, const EconomyInventory& inventory)
{
    Handler handler;
    {
        std::lock_guard<std::mutex> lock(handlerMutex_);
        handler = changed_;
    }
    if (handler && calls_.isPlaying(owner)) quietly([&handler, &owner, &inventory] { handler(owner, inventory); });
}

std::pair<std::optional<EconomyInventory>, bool> EconomyChanges::keepIfNewer(const std::string& owner, std::int64_t seq,
    const std::function<std::optional<Json>(const std::optional<Json>&)>& build, bool carryResync, bool unsure, const std::string& ended)
{
    std::pair<std::optional<Json>, bool> outcome;
    {
        const auto lock = keys_.lock(owner);
        outcome = copy_.keepLocked(owner, seq, build, carryResync, nullptr);
    }
    return tell(owner, outcome, unsure, ended);
}

std::pair<std::optional<EconomyInventory>, bool> EconomyChanges::tell(const std::string& owner, const std::pair<std::optional<Json>, bool>& outcome, bool unsure,
    const std::string& ended)
{
    if (!outcome.first) return {std::nullopt, false};
    const auto pending = fills_.pendingSlots(owner, fills_.clockMs(), ended);
    auto fresh = inventoryOf(*outcome.first, false, pending);
    if (outcome.second) hear(owner, inventoryOf(*outcome.first, unsure, pending));
    return {fresh, outcome.second};
}

void EconomyChanges::announce(const std::string& owner)
{
    const auto current = copy_.kept(owner);
    if (!current) return;
    hear(owner, inventoryOf(copy_.shown(owner, *current), copy_.resyncMarked(owner), fills_.pendingSlots(owner, fills_.clockMs())));
}

void EconomyChanges::keepFilledSlot(const std::string& owner, const Json& fill, const std::string& group, const std::string& emptyVersion)
{
    std::optional<EconomyInventory> told;
    const auto now = fills_.clockMs();
    {
        const auto lock = keys_.lock(owner);
        auto current = copy_.kept(owner);
        if (!current) return;
        if (fill["slot"].isObject() && fill["slot"]["index"].isInteger())
        {
            bool same = false;
            if (const Json* holder = eco::slotsOfGroup(*current, group))
                for (const auto& s : holder->items())
                    if (s.isObject() && s["index"].isInteger() && s["index"].asInt() == fill["slot"]["index"].asInt() && eco::text(s["state"]) == "EMPTY"
                        && eco::text(s["emptyVersion"]) == emptyVersion)
                        same = true;
            if (same)
            {
                eco::replaceSlot(*current, group, fill["slot"]);
                copy_.put(owner, *current);
                told = inventoryOf(copy_.shown(owner, *current), true, fills_.pendingSlots(owner, now));
            }
        }
        copy_.setResync(owner);
    }
    if (told) hear(owner, *told);
}
}  // namespace krtu::detail
