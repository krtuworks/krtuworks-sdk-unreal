#include "Api.h"

#include <algorithm>

namespace krtu::detail
{
namespace
{
bool apiAccepted(const PlayerCall& call, int status)
{
    return std::find(call.accept.begin(), call.accept.end(), status) != call.accept.end();
}
}  // namespace

std::int64_t queueWaitMs(const Error& err, std::atomic<std::int64_t>& backoffMs)
{
    if (err.retryAfter()) return static_cast<std::int64_t>(*err.retryAfter() * 1000);
    if (err.waiting()) return queueLongWaitMs;
    const auto next = (std::min)(static_cast<std::int64_t>(300000), (std::max)(static_cast<std::int64_t>(5000), backoffMs.load() * 2));
    backoffMs.store(next);
    return next;
}

Api::Api(const Resolved& opts, Identity& identity, HttpTransport& http, Clock& clock) : opts_(opts), identity_(identity), http_(http), clock_(clock)
{
}

std::string Api::url(const std::string& path, const QueryFields& query) const
{
    auto out = opts_.devOrigin + path;
    bool first = true;
    for (const auto& field : query)
    {
        if (!field.second) continue;
        out += (first ? "?" : "&") + urlEncode(field.first) + "=" + urlEncode(*field.second);
        first = false;
    }
    return out;
}

Answer Api::open(const std::string& path, const PlayerCall& call)
{
    HttpCall request;
    request.method = call.method;
    request.url = url(path, call.query);
    for (const auto& header : call.headers.all()) request.headers.set(header.first, header.second);
    auto answer = wire::send(http_, clock_, request);
    if (answer.status >= 400 && !apiAccepted(call, answer.status)) throw wire::errorOf(answer);
    return answer;
}

Answer Api::player(const std::string& path, const PlayerCall& call)
{
    return asPlayer(call.owner, call.expectGeneration, [this, &path, &call](const Credentials& credentials) { return send(path, call, credentials); }, call.accept);
}

std::string Api::ownerFor(const std::optional<std::string>& owner) const
{
    if (owner) return *owner;
    if (const auto* moment = boundMoment())
    {
        // A call made as of a moment (Client::atMoment) is that moment's player's, whoever plays by now.
        if (!moment->subject) throw Error("signed_out", "No player was signed in when the call was made.").asAuthLayer();
        return *moment->subject;
    }
    const auto current = identity_.player();
    if (!current) throw Error("signed_out", "No player is signed in.").asAuthLayer();
    return current->subject;
}

Answer Api::asPlayer(const std::optional<std::string>& ownerOf, const std::optional<int>& expectGeneration, const Dispatch& dispatch, const std::vector<int>& accept)
{
    const auto generation = expectGeneration.value_or(identity_.generation());
    if (identity_.generation() != generation) throw Error("context_changed", "The player changed while the call ran; it was dropped.").asAuthLayer();
    const auto owner = ownerFor(ownerOf);
    auto answer = attempt(dispatch, false, owner, expectGeneration);
    reportAccountEnd(answer, owner);
    if (answer.status == 401)
    {
        const auto code = wire::errorOf(answer).code();
        if (code == "token_expired" || code == "token_revoked" || code == "invalid_token")
        {
            answer = attempt(dispatch, true, owner, expectGeneration);
            reportAccountEnd(answer, owner);
        }
    }
    if (identity_.generation() != generation) throw Error("context_changed", "The player changed while the call ran; its answer was dropped.");
    if ((answer.status >= 300 || answer.status < 200) && std::find(accept.begin(), accept.end(), answer.status) == accept.end())
    {
        auto err = wire::errorOf(answer);
        if (err.code() == "account_merging") identity_.noteMerging(owner);
        throw err;
    }
    identity_.noteMergeEnded(owner);
    return answer;
}

void Api::reportAccountEnd(const Answer& answer, const std::string& owner)
{
    if (answer.status != 401) return;
    const auto err = wire::errorOf(answer);
    if (err.code() == "account_merged") identity_.markMerged(owner, err.details().getString("mergedInto"));
    if (err.code() == "account_deleted") identity_.markDeleted(owner);
}

Answer Api::attempt(const Dispatch& dispatch, bool forceRefresh, const std::string& owner, const std::optional<int>& expectGeneration)
{
    Credentials credentials;
    try
    {
        credentials = identity_.credentials(forceRefresh);
    }
    catch (Error& err)
    {
        // The credentials failed before the endpoint was called: no queue may read this as a refusal of its body.
        err.asAuthLayer();
        throw;
    }
    if (credentials.subject != owner || (expectGeneration && identity_.generation() != *expectGeneration))
        throw Error("context_changed", "The player changed while the call ran; it was dropped.").asAuthLayer();
    return dispatch(credentials);
}

Answer Api::send(const std::string& path, const PlayerCall& call, const Credentials& credentials)
{
    HttpCall request;
    request.method = call.method;
    request.url = url(path, call.query);
    request.headers.set("authorization", "Bearer " + credentials.accessToken);
    request.headers.set("x-krtu-build", opts_.build);
    for (const auto& header : call.headers.all()) request.headers.set(header.first, header.second);
    if (call.body) request.body = *call.body;
    if (call.json)
    {
        request.headers.set("content-type", "application/json");
        request.body = call.json->dump();
    }
    return wire::send(http_, clock_, request);
}
}  // namespace krtu::detail
