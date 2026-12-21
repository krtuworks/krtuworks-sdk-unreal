#include "EconomyCopy.h"

#include "EconomyParse.h"
#include "EconomySeasonNames.h"

namespace krtu::detail
{
std::optional<Json> EconomyCopy::kept(const std::string& owner)
{
    const auto stored = store_.get(keys_.of(owner));
    if (!stored) return std::nullopt;
    auto parsed = Json::parse(*stored);
    if (!parsed || !parsed->isObject()) return std::nullopt;
    return parsed;
}

std::optional<Json> EconomyCopy::names(const std::string& owner)
{
    const auto stored = store_.get(keys_.of(owner) + ":names");
    if (!stored) return std::nullopt;
    auto parsed = Json::parse(*stored);
    if (!parsed || !parsed->isObject()) return std::nullopt;
    return parsed;
}

Json EconomyCopy::shownWith(const Json& kept, const std::optional<Json>& named) const
{
    if (!named) return kept;
    const Json& own = (*named)[tag()]["seasons"];
    return eco::withSeasonNames(kept, own.isObject() ? own : Json::object());
}

Json EconomyCopy::shown(const std::string& owner, const Json& kept)
{
    return shownWith(kept, names(owner));
}

std::pair<std::optional<Json>, bool> EconomyCopy::keepLocked(const std::string& owner, std::int64_t seq,
    const std::function<std::optional<Json>(const std::optional<Json>&)>& build, bool carryResync, const Json* answer)
{
    const auto key = keys_.of(owner);
    const auto current = kept(owner);
    auto named = names(owner);
    const auto appliedText = store_.get(key + ":applied");
    const auto applied = appliedText ? Json::parse(*appliedText) : std::nullopt;
    const auto write = [&](std::optional<Json>& all)
    {
        if (!all) all = Json::object();
        (*all)[tag()] = Json::object({{"seq", seq}, {"seasons", eco::seasonNamesOf(*answer)}});
        store_.set(key + ":names", all->dump());
    };
    if (current && applied && applied->isInteger() && applied->asInt() >= seq)
    {
        // a copy from before names were kept per language stays as it is: nothing says which language its names are in
        const Json& had = named ? (*named)[tag()]["seq"] : Json();
        if (named && answer && (had.isInteger() ? had.asInt() : 0) < seq) write(named);
        return {shownWith(*current, named), false};
    }
    auto raw = build(current);
    if (!raw) return {std::nullopt, false};
    if (answer) write(named);
    store_.set(key, raw->dump());
    store_.set(key + ":applied", std::to_string(seq));
    if (!carryResync) store_.remove(key + ":resync");
    return {answer ? raw : std::optional<Json>(shownWith(*raw, named)), true};
}

void EconomyCopy::put(const std::string& owner, const Json& copy)
{
    store_.set(keys_.of(owner), copy.dump());
}

bool EconomyCopy::resyncMarked(const std::string& owner)
{
    return store_.get(keys_.of(owner) + ":resync").has_value();
}

void EconomyCopy::setResync(const std::string& owner)
{
    store_.set(keys_.of(owner) + ":resync", "1");
}

void EconomyCopy::markResyncLocked(const std::string& owner)
{
    if (kept(owner)) setResync(owner);
}

void EconomyCopy::markResync(const std::string& owner)
{
    const auto lock = keys_.lock(owner);
    markResyncLocked(owner);
}

Json EconomyCopy::patched(const Json& current, const Json& fill)
{
    using eco::text;
    auto copy = std::optional<Json>(current);
    if (fill["slot"].isObject()) eco::replaceSlot(*copy, eco::textOrNothing(fill["group"]).value_or(eco::defaultGroup), fill["slot"]);
    if (fill["wallet"].isObject())
    {
        auto& wallets = (*copy)["wallets"];
        bool found = false;
        for (auto& w : wallets.items())
            if (w.isObject() && text(w["currency"]) == text(fill["wallet"]["currency"]))
            {
                w = fill["wallet"];
                found = true;
            }
        if (!found) wallets.push(fill["wallet"]);
    }
    return *copy;
}
}  // namespace krtu::detail
