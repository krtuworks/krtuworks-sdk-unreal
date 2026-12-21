#pragma once

#include "KrtuworksCore/Export.h"

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace krtu
{
/// HTTP headers by name in any case (kept lowercase), one value each.
class KRTU_API Headers
{
public:
    void set(std::string_view name, std::string value);
    std::optional<std::string> get(std::string_view name) const;
    bool has(std::string_view name) const { return get(name).has_value(); }
    void remove(std::string_view name);
    const std::vector<std::pair<std::string, std::string>>& all() const noexcept { return entries_; }

private:
    std::vector<std::pair<std::string, std::string>> entries_;
};

/// One HTTP request as the SDK makes it.
struct KRTU_API HttpCall
{
    std::string method = "GET";
    std::string url;
    Headers headers;
    /// The raw body; empty when there is none.
    std::string body;
    /// How long the call may take, in seconds; 0 leaves it to the transport's size-based limit (HttpLimits::secondsFor).
    int timeoutSeconds = 0;
};

/// One HTTP answer: status, headers and the raw body.
struct KRTU_API HttpAnswer
{
    int status = 0;
    Headers headers;
    std::string body;

    std::optional<std::string> header(std::string_view name) const { return headers.get(name); }
};

/// How long a call may take, from sending to the last byte of the answer: the base time and, for a big body or a big answer, the time a slow connection
/// needs for the bytes (64 KiB per second: a save of 30 MB gets about 8 minutes).
struct KRTU_API HttpLimits
{
    static constexpr int baseSeconds = 30;
    static constexpr std::int64_t slowestBytesPerSecond = 64 * 1024;

    /// The time a call sending `bodyBytes` bytes and expecting `answerBytes` back is given, in seconds.
    static constexpr int secondsFor(std::int64_t bodyBytes, std::int64_t answerBytes = 0) noexcept
    {
        const std::int64_t moved = (bodyBytes > 0 ? bodyBytes : 0) + (answerBytes > 0 ? answerBytes : 0);
        return baseSeconds + static_cast<int>((moved + slowestBytesPerSecond - 1) / slowestBytesPerSecond);
    }

    /// The biggest answer the server gives (a player's file).
    static constexpr std::int64_t largestAnswerBytes = 32LL * 1024 * 1024;

    /// How big an answer the header `name: value` announces (at most the biggest there is); 0 for any other header, and for a value that is not a whole number.
    static std::int64_t announcedBytes(std::string_view name, std::string_view value) noexcept;
};

/// How the SDK talks HTTP. send() blocks until the answer is complete and is called from the SDK's own
/// threads, never from the game thread; the Unreal layer implements it with the engine's HTTP module.
/// A failure to get any answer throws krtu::Error("network_error").
class KRTU_API HttpTransport
{
public:
    virtual ~HttpTransport() = default;
    virtual HttpAnswer send(const HttpCall& call) = 0;
    /// The network is going away (the engine is quitting): no call starts from now on, one waiting for its answer ends with
    /// `network_error`, and this returns once none is inside `send`. A transport that cannot be cut keeps the default (nothing).
    virtual void close() {}
};

/// `text` percent-encoded the way URIs want it (RFC 3986 unreserved characters kept).
KRTU_API std::string urlEncode(std::string_view text);
/// `text` with %XX decoded and, when `plusIsSpace`, `+` read as a space (form and query encoding).
KRTU_API std::string urlDecode(std::string_view text, bool plusIsSpace);
}  // namespace krtu
