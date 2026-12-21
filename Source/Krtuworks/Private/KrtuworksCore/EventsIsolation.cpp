#include "EventsIsolation.h"

#include <algorithm>
#include <iterator>

namespace krtu::detail
{
Isolation isolateFailure(EventQueueState& state, const FrozenBatch& batch, std::int64_t now, bool others)
{
    if (!state.batch || state.batch->batchId != batch.batchId) return Isolation::Retry;
    ++state.batch->failures;
    if (batch.events.size() > 1)
    {
        if (state.batch->failures < eventsSplitAfter) return Isolation::Retry;
        const auto half = static_cast<std::ptrdiff_t>((batch.events.size() + 1) / 2);
        std::vector<WireEvent> order(batch.events.begin() + half, batch.events.end());
        order.insert(order.end(), batch.events.begin(), batch.events.begin() + half);
        state.pending.insert(state.pending.begin(), order.begin(), order.end());
        state.limit = static_cast<std::size_t>(half);
        state.batch.reset();
        return Isolation::Split;
    }
    const auto& event = batch.events.front();
    auto& suspect = state.suspects[event.id];
    if (suspect.fails >= eventsSuspectAfter && state.okAt.value_or(0) > suspect.at)
    {
        state.suspects.erase(event.id);
        ++state.dropped;
        state.batch.reset();
        return Isolation::Dropped;
    }
    ++suspect.fails;
    suspect.at = now;
    if (!others) return Isolation::Retry;
    state.batch.reset();
    return Isolation::Behind;
}

void acceptedBatch(EventQueueState& state, const FrozenBatch& batch, std::int64_t now, bool others)
{
    state.okAt = now;
    for (const auto& event : batch.events) state.suspects.erase(event.id);
    if (state.pending.empty() && !others) state.limit.reset();
}
}  // namespace krtu::detail
