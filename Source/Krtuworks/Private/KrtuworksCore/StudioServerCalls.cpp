#include "StudioServerCalls.h"

#include <algorithm>
#include <cctype>

namespace krtu::detail
{
namespace
{
bool localHost(const std::string& host)
{
    return host == "localhost" || host == "127.0.0.1" || host == "[::1]";
}

/// The host of an absolute http(s) address: lowercase, no port, nothing when the address has a user name or no host.
std::optional<std::string> hostOf(const std::string& url, std::size_t schemeEnd)
{
    const auto authorityEnd = url.find_first_of("/?#", schemeEnd);
    auto authority = url.substr(schemeEnd, authorityEnd == std::string::npos ? std::string::npos : authorityEnd - schemeEnd);
    if (authority.empty() || authority.find('@') != std::string::npos) return std::nullopt;
    const auto portAt = authority.rfind(':');
    if (portAt != std::string::npos && authority.find(']', portAt) == std::string::npos) authority.erase(portAt);
    std::transform(authority.begin(), authority.end(), authority.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    if (authority.empty()) return std::nullopt;
    return authority;
}

void requireStudioUrl(const std::string& url)
{
    static const std::string https = "https://";
    static const std::string http = "http://";
    const bool secure = url.compare(0, https.size(), https) == 0;
    const bool plain = url.compare(0, http.size(), http) == 0;
    const auto host = secure || plain ? hostOf(url, secure ? https.size() : http.size()) : std::nullopt;
    if (!host) throw Error("invalid_request", "The studio server's address must be an https URL.");
    if (plain && !localHost(*host)) throw Error("invalid_request", "A studio server is reached over https; http is for localhost only.");
}

/// The call as the game asked, checked; the token is set over any `authorization` the game wrote.
HttpCall callOf(const std::string& url, const StudioRequest& request)
{
    if (request.json && request.body) throw Error("invalid_request", "A call has a JSON body or a raw body, not both.");
    if (request.timeoutMs && *request.timeoutMs <= 0) throw Error("invalid_request", "The timeout is a positive number of milliseconds.");
    if (request.method.empty() || !std::all_of(request.method.begin(), request.method.end(), [](unsigned char c) { return std::isalpha(c) != 0; }))
        throw Error("invalid_request", "The method is a word of letters.");
    requireStudioUrl(url);
    HttpCall call;
    call.url = url;
    call.method = request.method;
    std::transform(call.method.begin(), call.method.end(), call.method.begin(), [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
    for (const auto& header : request.headers.all()) call.headers.set(header.first, header.second);
    if (request.body) call.body = *request.body;
    if (request.json)
    {
        call.headers.set("content-type", "application/json");
        call.body = request.json->dump();
    }
    if (request.timeoutMs) call.timeoutSeconds = static_cast<int>((std::min<std::int64_t>(*request.timeoutMs, 24LL * 3600 * 1000) + 999) / 1000);
    return call;
}
}  // namespace

StudioServerCalls::StudioServerCalls(Api& api, Identity& identity, StudioServerTokens& tokens, HttpTransport& http) : api_(api), identity_(identity), tokens_(tokens), http_(http)
{
}

std::string StudioServerCalls::token()
{
    const auto generation = identity_.generation();
    const auto owner = api_.ownerFor(std::nullopt);
    const auto made = tokens_.token(owner, generation);
    if (identity_.generation() != generation) throw Error("context_changed", "The player changed while the token was made; it was dropped.");
    return made;
}

StudioAnswer StudioServerCalls::request(const std::string& url, const StudioRequest& request)
{
    auto call = callOf(url, request);
    const auto generation = identity_.generation();
    const auto owner = api_.ownerFor(request.owner);
    const auto narrow = tokens_.token(owner, generation);
    if (identity_.generation() != generation) throw Error("context_changed", "The player changed while the token was made; the call was not sent.");
    // Only the studio's own status is read from the answer: its clock and its JSON are never taken for the SDK's.
    call.headers.set("authorization", "Bearer " + narrow);
    const auto answer = http_.send(call);
    if (answer.status == 401) tokens_.drop(owner, narrow);
    if (identity_.generation() != generation) throw Error("context_changed", "The player changed while the call ran; its answer was dropped.");
    StudioAnswer made;
    made.status = answer.status;
    made.headers = answer.headers;
    made.body = answer.body;
    return made;
}
}  // namespace krtu::detail
