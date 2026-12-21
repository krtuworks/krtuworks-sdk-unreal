#pragma once

#include <optional>
#include <string>

#include "Api.h"

namespace krtu::detail
{
/// The economy's calls to the server and who plays: a call is made for one player and goes only with that player's token.
class EconomyCalls
{
public:
    EconomyCalls(Api& api, Identity& identity) : api_(api), identity_(identity) {}

    /// Whoever plays; throws `signed_out` when nobody does.
    std::string player() const;
    std::optional<std::string> subject() const;
    bool isPlaying(const std::string& owner) const;
    int generation() const { return identity_.generation(); }
    /// Throws `context_changed` unless `owner` still plays in sign-in `turn`.
    void stillOwner(const std::string& owner, int turn) const;
    Answer call(const std::string& owner, std::optional<int> turn, const std::string& path, const std::string& method = "GET", std::optional<Json> json = std::nullopt,
        QueryFields query = {}) const;
    /// Whether a failed write may have been committed by the server: anything but a refusal that was answered (4xx) or a failure
    /// before the request was sent. A cut or missing answer, a timeout and a 5xx leave it unknown.
    static bool mayHaveReachedServer(const Error& err);

private:
    Api& api_;
    Identity& identity_;
};
}  // namespace krtu::detail
