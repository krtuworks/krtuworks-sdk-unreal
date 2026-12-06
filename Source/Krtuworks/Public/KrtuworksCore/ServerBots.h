#pragma once

// The server side of the bot pool. It exists only for server targets and the editor (UE_SERVER or WITH_EDITOR): a Game or
// Client target never sees these declarations and the library holds no code for them.
#if (defined(UE_SERVER) && UE_SERVER) || WITH_EDITOR

#include "KrtuworksCore/Export.h"
#include "KrtuworksCore/Http.h"

#include <cstdint>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <vector>

namespace krtu
{
class Error;

/// The app's server credential: a client id and its secret, from the owner or the partner console.
struct KRTU_API ServerCredential
{
    std::string clientId;
    std::string clientSecret;
};

/// One bot of the pool.
struct KRTU_API PoolBot
{
    /// The id your app knows the bot by, the same for every draw.
    std::string subject;
    std::string username;
    /// The bot picture's address; nothing when it has none.
    std::optional<std::string> picture;
    /// ISO 3166-1 alpha-2.
    std::string country;
    std::string joinedOn;
};

/// What to draw. `drawId` empty: a fresh draw; the one a failed call carried (`ServerBots::drawIdOf`): that draw again.
struct KRTU_API BotDrawInput
{
    /// 1 to 100.
    int count = 1;
    /// Subjects not to draw (at most 500); two draws can return the same bot.
    std::vector<std::string> exclude;
    /// A UUIDv7 made for this draw.
    std::string drawId;
};

struct KRTU_API BotDrawResult
{
    /// The draw this answer belongs to: send it again to get the same bots.
    std::string drawId;
    /// Shorter than `requested`, or empty, when the pool could not give them all.
    std::vector<PoolBot> bots;
    int requested = 0;
    /// How many bots the pool could give now.
    int available = 0;
};

/// Server side only: draws bots from the pool (`POST /v1/apps/{slug}/bots/draw`). Blocks; call it off the game thread.
class KRTU_API ServerBots
{
public:
    /// `http` is the transport to send with (the Unreal layer's `MakeServerBots` gives the engine's); throws
    /// std::invalid_argument for a slug or credential that cannot be right.
    ServerBots(std::shared_ptr<HttpTransport> http, std::string slug, ServerCredential credential, std::string idOrigin = "https://id.krtuworks.com",
        std::string devOrigin = "https://dev.krtuworks.com");
    ~ServerBots();
    ServerBots(const ServerBots&) = delete;
    ServerBots& operator=(const ServerBots&) = delete;

    /// It never repeats a draw by itself: after a network error or a 503 call it again with `drawId` from `drawIdOf`. Errors carry the
    /// server's code (`bot_pool_not_enabled` 403, `draw_id_reused` and `draw_id_expired` 409) and the draw's id in `details()["drawId"]`.
    BotDrawResult draw(const BotDrawInput& input);

    /// The draw an error belongs to (set on every error `draw` raises).
    static std::optional<std::string> drawIdOf(const Error& error);

private:
    struct State;
    std::unique_ptr<State> state_;
};
}  // namespace krtu

#endif
