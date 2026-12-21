#include "EconomyReads.h"

#include "EconomyParse.h"

namespace krtu::detail
{
EconomyReads::EconomyReads(const Resolved& opts, const EconomyKeys& keys, const EconomyCalls& calls, EconomyCopy& copy, EconomyFlights& flights,
    EconomyFillStore& fills, EconomyChanges& changes, SessionId sessionId, std::function<void(const std::string& owner)> beforeRead)
    : opts_(opts), keys_(keys), calls_(calls), copy_(copy), flights_(flights), fills_(fills), changes_(changes), sessionId_(std::move(sessionId)),
      beforeRead_(std::move(beforeRead))
{
}

EconomyInventory EconomyReads::inventory()
{
    const auto owner = calls_.player();
    beforeRead_(owner);
    const auto seq = flights_.begin(owner);
    Json raw;
    try
    {
        raw = calls_.call(owner, std::nullopt, "/v1/me/economy", "GET", std::nullopt, {{"locale", opts_.locale}}).body();
    }
    catch (...)
    {
        flights_.finish(owner, seq);
        throw;
    }
    return answered(owner, seq, raw);
}

EconomyInventory EconomyReads::answered(const std::string& owner, std::int64_t seq, const Json& raw)
{
    std::optional<EconomyInventory> aside;
    std::pair<std::optional<Json>, bool> outcome{std::nullopt, false};
    const auto now = fills_.clockMs();
    {
        const auto lock = keys_.lock(owner);
        const auto wrote = flights_.leave(owner, seq, false).wrote;
        if (wrote || !fills_.pending(owner, now).empty()) aside = setAsideLocked(owner, raw, now);
        else outcome = copy_.keepLocked(owner, seq, [&raw](const std::optional<Json>&) { return std::optional<Json>(raw); }, false, &raw);
    }
    if (aside) return *aside;
    const auto told = changes_.tell(owner, outcome, false);
    return told.first ? *told.first : inventoryOf(raw, false, fills_.pendingSlots(owner, fills_.clockMs()));
}

EconomyInventory EconomyReads::setAsideLocked(const std::string& owner, const Json& raw, std::int64_t now)
{
    const auto current = copy_.kept(owner);
    const auto pending = fills_.pendingSlots(owner, now);
    if (!current) return inventoryOf(raw, true, pending);
    copy_.setResync(owner);
    return inventoryOf(copy_.shown(owner, *current), true, pending);
}

std::optional<EconomyInventory> EconomyReads::keptInventory()
{
    const auto current = calls_.subject();
    if (!current) return std::nullopt;
    const auto copy = copy_.kept(*current);
    if (!copy || calls_.subject() != current) return std::nullopt;
    return inventoryOf(copy_.shown(*current, *copy), true, fills_.pendingSlots(*current, fills_.clockMs()));
}

EconomyCatalog EconomyReads::catalog()
{
    const auto owner = calls_.player();
    const auto session = opts_.game() && opts_.traits().sale != PlatformSale::None ? sessionId_(false) : std::nullopt;
    return eco::catalogOf(calls_.call(owner, std::nullopt, "/v1/me/economy/catalog", "GET", std::nullopt, {{"sessionId", session}}).body());
}
}  // namespace krtu::detail
