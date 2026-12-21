#include "ClientTick.h"

namespace krtu::detail
{
namespace
{
constexpr std::int64_t tickConfigMs = 5 * 60000;
}  // namespace

ClientTick::ClientTick(const Parts& parts) : p_(parts)
{
}

void ClientTick::begin()
{
    lastConfigAt_.store(p_.context.uptimeMs() - tickConfigMs);
}

void ClientTick::tick()
{
    const auto now = p_.context.uptimeMs();
    quietly([this] {
        if (p_.sessions.due()) p_.presence.onHeartbeat();
    });
    quietly([this] { p_.crashes.tick(); });
    if (p_.events.persistDue()) quietly([this] { p_.events.persist(); });
    p_.mirror.storeStats(false);
    if (p_.clientConfig.sessionsWanted()) p_.sessions.retryOpen();
    if (p_.files.scheduledDue()) quietly([this] { p_.mirror.sentSettings(p_.files.sendScheduled(false)); });
    quietly([this] { p_.announcements.tick(); });
    if (p_.flusher.due(now) || p_.announcements.due()) quietly([this] { p_.flusher.flush(); });
    if (now - lastConfigAt_.load() >= tickConfigMs)
    {
        lastConfigAt_.store(now);
        quietly([this] { p_.clientConfig.refresh(); });
        quietly([this] { p_.presence.refresh(); });
    }
}
}  // namespace krtu::detail
