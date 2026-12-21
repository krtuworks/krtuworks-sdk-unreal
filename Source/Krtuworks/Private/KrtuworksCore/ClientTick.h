#pragma once

#include <atomic>
#include <cstdint>
#include <functional>

#include "Announcements.h"
#include "ClientConfig.h"
#include "ClientContext.h"
#include "Crashes.h"
#include "Events.h"
#include "Files.h"
#include "Flusher.h"
#include "PlatformMirror.h"
#include "Presence.h"
#include "Sessions.h"

namespace krtu::detail
{
/// What the client does at each beat of its loop: the session's heartbeat, the queues' timers, the scheduled settings
/// saves, the send when it is due, and the config read every five minutes. The host calls it itself when the client has no
/// loop of its own. `lastConfigAt_` is atomic; nothing else is held and no lock is taken here.
class ClientTick
{
public:
    struct Parts
    {
        ClientContext& context;
        SessionKeeper& sessions;
        Presence& presence;
        CrashReports& crashes;
        EventQueue& events;
        PlatformMirror& mirror;
        ClientConfig& clientConfig;
        Files& files;
        Announcements& announcements;
        Flusher& flusher;
    };

    explicit ClientTick(const Parts& parts);

    /// The server's config is asked for on the first beat, not before the game can go on.
    void begin();
    void tick();

private:
    Parts p_;
    std::atomic<std::int64_t> lastConfigAt_{0};
};
}  // namespace krtu::detail
