#pragma once

#include <atomic>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "Identity.h"
#include "Infrastructure.h"

namespace krtu::detail
{
using QueryFields = std::vector<std::pair<std::string, std::optional<std::string>>>;

struct PlayerCall
{
    std::string method = "GET";
    QueryFields query;
    /// A JSON body (sent as application/json).
    std::optional<Json> json;
    /// A raw body with its own content type in `headers`.
    std::optional<std::string> body;
    Headers headers;
    /// Statuses that are answers, not failures (304, 202 …); 2xx always are.
    std::vector<int> accept;
    /// The player the call is made for (a queue's owner, a stored save's). Default: whoever plays when the call
    /// starts. The call goes only with that player's token; with any other it is not sent.
    std::optional<std::string> owner;
    /// The sign-in the call belongs to (Identity::generation() when a longer flow began): checked before anything is sent
    /// and when the answer comes, so a flow never goes on with a later sign-in of the same player.
    std::optional<int> expectGeneration;
};

/// How long a queue waits after `err` before its next send: the server's Retry-After; else a failure that only a
/// change elsewhere lifts (a waiting code, a refused refresh) waits long; else it doubles from 5 seconds up to 5
/// minutes (`backoffMs` holds the doubling and is updated).
std::int64_t queueWaitMs(const Error& err, std::atomic<std::int64_t>& backoffMs);
/// The long wait after a failure only a change elsewhere lifts (a frozen app, a ban, a merge in progress).
constexpr std::int64_t queueLongWaitMs = 15LL * 60LL * 1000LL;

/// The player's calls to the server (`/v1`, Bearer + X-Krtu-Build). Same rules as krtuworks-sdk-js/src/api.ts.
class Api
{
public:
    Api(const Resolved& opts, Identity& identity, HttpTransport& http, Clock& clock);

    std::string url(const std::string& path, const QueryFields& query) const;
    /// A call without a player (the remote config).
    Answer open(const std::string& path, const PlayerCall& call);
    /// A player's call, for `call.owner` (or whoever plays now). Every attempt sends only with a token of that
    /// player: when the token in hand is another one's (the player changed while it was fetched, or before the
    /// retry after a 401), nothing is sent (`context_changed`). An expired or revoked token is refreshed once and
    /// the call made again; a merged or deleted account is reported to the identity, from the retried answer too; an answer that arrives after the
    /// player changed is dropped too, so it can never land in another player's state.
    Answer player(const std::string& path, const PlayerCall& call);

    /// Makes one request with the credentials of `owner` (or whoever plays now, or the player of a bound moment) and returns its answer. `dispatch` builds and
    /// sends the request from the credentials it is given, and is the only part that differs between a /v1 call and any other call a player's token
    /// authorizes. The rules of `player` all hold: the owner's token only, nothing sent for another player's, one refresh and one more try after a 401 that names
    /// an expired or revoked token, a merged or deleted account reported to the identity, an answer that arrives after the player changed dropped. A status
    /// outside 2xx and `accept` throws the server's error.
    using Dispatch = std::function<Answer(const Credentials&)>;
    Answer asPlayer(const std::optional<std::string>& owner, const std::optional<int>& expectGeneration, const Dispatch& dispatch, const std::vector<int>& accept);
    /// The player a call is made for: `owner`, else the player of the bound moment, else whoever plays now. Throws `signed_out` when nobody does.
    std::string ownerFor(const std::optional<std::string>& owner) const;

private:
    /// A 401 that names a merged or deleted account is told to the identity, for the first answer and the one after the refresh alike.
    void reportAccountEnd(const Answer& answer, const std::string& owner);
    Answer attempt(const Dispatch& dispatch, bool forceRefresh, const std::string& owner, const std::optional<int>& expectGeneration);
    Answer send(const std::string& path, const PlayerCall& call, const Credentials& credentials);

    const Resolved& opts_;
    Identity& identity_;
    HttpTransport& http_;
    Clock& clock_;
};
}  // namespace krtu::detail
