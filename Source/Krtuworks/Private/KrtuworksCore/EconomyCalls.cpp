#include "EconomyCalls.h"

namespace krtu::detail
{
std::string EconomyCalls::player() const
{
    const auto current = identity_.player();
    if (!current) throw Error("signed_out", "No player is signed in.");
    return current->subject;
}

std::optional<std::string> EconomyCalls::subject() const
{
    const auto current = identity_.player();
    return current ? std::optional<std::string>(current->subject) : std::nullopt;
}

bool EconomyCalls::isPlaying(const std::string& owner) const
{
    return subject() == std::optional<std::string>(owner);
}

void EconomyCalls::stillOwner(const std::string& owner, int turn) const
{
    const auto current = identity_.player();
    if (!current || current->subject != owner || identity_.generation() != turn)
        throw Error("context_changed", "The player changed while the purchase ran; nothing more was sent.");
}

Answer EconomyCalls::call(const std::string& owner, std::optional<int> turn, const std::string& path, const std::string& method, std::optional<Json> json, QueryFields query) const
{
    PlayerCall request;
    request.method = method;
    request.json = std::move(json);
    request.query = std::move(query);
    request.owner = owner;
    request.expectGeneration = turn;
    return api_.player(path, request);
}

bool EconomyCalls::mayHaveReachedServer(const Error& err)
{
    if (err.authLayer() || err.code() == "signed_out") return false;
    if (err.code() == "network_error") return true;
    return !(err.status() >= 400 && err.status() < 500);
}
}  // namespace krtu::detail
