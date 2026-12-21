#pragma once

#include <cstdint>

#include "Events.h"

namespace krtu::detail
{
/// How many times in a row a batch is refused with a server error before it is cut in two to find what the server chokes on.
constexpr int eventsSplitAfter = 3;
/// How many times in a row one event alone is refused with a server error before it can be given up.
constexpr int eventsSuspectAfter = 5;

/// What became of a batch the server refused with an error of its own (a 500): `retry` after a wait, `split` at once, `behind` (one event; the caller
/// puts it behind everything waiting), or `dropped` (one event).
enum class Isolation
{
    Retry,
    Split,
    Behind,
    Dropped
};

/// Finds the event a server refuses for ever (a 500 that no wait changes) without blocking the ones behind it and without losing events to an outage. A
/// batch refused `eventsSplitAfter` times in a row goes back as two halves, the second one first, and the queue then sends smaller batches. One event
/// refused `eventsSuspectAfter` times is put at the back of the queue (`others`: something else waits); it is given up only when the server answered
/// another batch of the queue well after its last refusal and then refuses it again, so a server that is simply down never costs an event (and one
/// that stays down leaves the event to the queue's age limit). `state.batch` is the frozen batch the refusal is about.
Isolation isolateFailure(EventQueueState& state, const FrozenBatch& batch, std::int64_t now, bool others);

/// The server took a batch: it is up, and what that batch held is not suspected.
void acceptedBatch(EventQueueState& state, const FrozenBatch& batch, std::int64_t now, bool others);
}  // namespace krtu::detail
