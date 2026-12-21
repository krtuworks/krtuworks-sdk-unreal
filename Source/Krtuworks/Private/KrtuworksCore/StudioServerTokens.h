#pragma once

#include <map>
#include <memory>
#include <mutex>
#include <string>

#include "Api.h"

namespace krtu::detail
{
/// The narrow server token of a player (Krtuworks ID `/v1/server-token`): short-lived, made for the studio's own server, never valid at Krtuworks' /v1.
/// Kept per player until 30 seconds before it ends; one request at a time per player (the others wait and read what it got).
///
/// An entry belongs to the sign-in it was fetched under (`Identity::generation()`) and is read only while that is still the sign-in, so a token can
/// never be handed to another player; `forget` drops every entry when the player changes. `mutex_` guards the map and the entries' contents and is
/// never held across a call; a slot's `flight` lock is held across the fetch (which takes the identity's locks like any call) and `mutex_` is taken under it, never the other way round.
class StudioServerTokens
{
public:
    /// Tokens are used until this long before they end.
    static constexpr std::int64_t marginMs = 30 * 1000;

    StudioServerTokens(const Resolved& opts, Api& api, Identity& identity, HttpTransport& http, Clock& clock);

    /// The token of `owner`, who must be the player of sign-in `generation`; fetched (refreshing the player's own token once when the server says it ended)
    /// when none is held. Throws `context_changed` when another player plays, the server's error otherwise.
    std::string token(const std::string& owner, int generation);
    /// A studio server refused `token` of `owner`: the next call fetches a new one. A newer token of the same player stays.
    void drop(const std::string& owner, const std::string& token);
    /// Every token goes (sign-out, merge, deletion, another player).
    void forget();

private:
    struct Held
    {
        std::string token;
        std::int64_t expiresAtMs = 0;
        int generation = 0;
    };
    struct Slot
    {
        std::mutex flight;
        std::optional<Held> held;
    };

    std::shared_ptr<Slot> slotOf(const std::string& owner);
    std::optional<std::string> fresh(const std::string& owner, const Slot& slot, int generation);
    Held fetch(const std::string& owner, int generation);
    void keep(const std::string& owner, const std::shared_ptr<Slot>& slot, const Held& held);

    const Resolved& opts_;
    Api& api_;
    Identity& identity_;
    HttpTransport& http_;
    Clock& clock_;
    std::mutex mutex_;
    std::map<std::string, std::shared_ptr<Slot>> slots_;
};
}  // namespace krtu::detail
