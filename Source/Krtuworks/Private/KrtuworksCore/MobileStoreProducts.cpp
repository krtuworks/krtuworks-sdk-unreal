#include "MobileStore.h"

namespace krtu
{
namespace
{
std::optional<StorePricePhase> pricePhaseOf(const Json& wire)
{
    const auto price = wire.getString("localizedPrice");
    const auto micros = wire.getInt("priceMicros");
    const auto period = wire.getString("period");
    const auto cycles = wire.getInt("cycles");
    const auto repeats = wire.getBool("repeats");
    if (!price || !micros || !period || period->empty() || !cycles || *cycles < 0 || !repeats) return std::nullopt;
    StorePricePhase phase;
    phase.localizedPrice = *price;
    phase.currency = wire.getString("currency");
    phase.priceMicros = *micros;
    phase.period = *period;
    phase.cycles = static_cast<int>(*cycles);
    phase.repeatsUntilCancelled = *repeats;
    return phase;
}
}  // namespace

StoreProduct storeProductOf(const Json& wire)
{
    StoreProduct product;
    product.id = wire.getString("id").value_or("");
    product.title = wire.getString("title").value_or("");
    product.localizedPrice = wire.getString("localizedPrice").value_or("");
    product.currency = wire.getString("currency");
    product.priceMicros = wire.getInt("priceMicros");
    if (wire["phases"].isArray())
    {
        for (const Json& item : wire["phases"].items())
        {
            const auto phase = pricePhaseOf(item);
            if (!phase)
            {
                product.phases.clear();
                break;
            }
            product.phases.push_back(*phase);
        }
    }
    return product;
}
}  // namespace krtu
