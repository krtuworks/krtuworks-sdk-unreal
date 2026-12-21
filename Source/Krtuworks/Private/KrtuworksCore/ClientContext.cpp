#include "ClientContext.h"

namespace krtu::detail
{
ClientContext::ClientContext(Identity& identity, Clock& clock) : identity_(identity), clock_(clock), started_(std::chrono::steady_clock::now())
{
}

std::optional<std::string> ClientContext::subject() const
{
    if (const auto* moment = boundMoment()) return moment->subject;
    const auto current = identity_.player();
    if (!current) return std::nullopt;
    return current->subject;
}

CallMoment ClientContext::moment() const
{
    CallMoment made;
    made.subject = subject();
    made.createdAt = isoNow();
    made.monotonicMs = clock_.monotonicMs();
    return made;
}

std::int64_t ClientContext::uptimeMs() const
{
    return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - started_).count();
}
}  // namespace krtu::detail
