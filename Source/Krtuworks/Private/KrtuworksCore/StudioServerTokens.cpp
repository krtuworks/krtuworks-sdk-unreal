#include "StudioServerTokens.h"

namespace krtu::detail
{
StudioServerTokens::StudioServerTokens(const Resolved& opts, Api& api, Identity& identity, HttpTransport& http, Clock& clock)
    : opts_(opts), api_(api), identity_(identity), http_(http), clock_(clock)
{
}

std::shared_ptr<StudioServerTokens::Slot> StudioServerTokens::slotOf(const std::string& owner)
{
    std::lock_guard<std::mutex> lock(mutex_);
    auto& slot = slots_[owner];
    if (!slot) slot = std::make_shared<Slot>();
    return slot;
}

std::optional<std::string> StudioServerTokens::fresh(const std::string& owner, const Slot& slot, int generation)
{
    std::lock_guard<std::mutex> lock(mutex_);
    if (!slot.held || slot.held->generation != generation || identity_.generation() != generation) return std::nullopt;
    const auto playing = identity_.player();
    if (!playing || playing->subject != owner) return std::nullopt;
    if (clock_.serverNowMs() >= slot.held->expiresAtMs - marginMs) return std::nullopt;
    return slot.held->token;
}

std::string StudioServerTokens::token(const std::string& owner, int generation)
{
    const auto slot = slotOf(owner);
    std::lock_guard<std::mutex> flight(slot->flight);
    if (const auto held = fresh(owner, *slot, generation)) return *held;
    const auto made = fetch(owner, generation);
    keep(owner, slot, made);
    return made.token;
}

StudioServerTokens::Held StudioServerTokens::fetch(const std::string& owner, int generation)
{
    const auto answer = api_.asPlayer(
        owner, generation,
        [this](const Credentials& credentials) {
            return wire::send(http_, clock_, wire::form(opts_.idOrigin + "/v1/server-token", {{"client_id", opts_.clientId}, {"subject_token", credentials.accessToken}}));
        },
        {});
    const auto token = answer.body().getString("access_token");
    if (!token || token->empty()) throw Error("invalid_response", "The server-token answer holds no access token.");
    Held held;
    held.token = *token;
    held.generation = generation;
    const auto claims = jwtClaims(*token);
    const auto ends = claims.getInt("exp");
    const auto lifetime = answer.body().getInt("expires_in");
    held.expiresAtMs = ends ? *ends * 1000 : clock_.serverNowMs() + lifetime.value_or(0) * 1000;
    return held;
}

void StudioServerTokens::keep(const std::string& owner, const std::shared_ptr<Slot>& slot, const Held& held)
{
    std::lock_guard<std::mutex> lock(mutex_);
    // A player change while the fetch ran emptied the map: this token is for nobody now.
    const auto found = slots_.find(owner);
    if (found == slots_.end() || found->second != slot || identity_.generation() != held.generation) return;
    slot->held = held;
}

void StudioServerTokens::drop(const std::string& owner, const std::string& token)
{
    std::lock_guard<std::mutex> lock(mutex_);
    const auto found = slots_.find(owner);
    if (found != slots_.end() && found->second->held && found->second->held->token == token) found->second->held.reset();
}

void StudioServerTokens::forget()
{
    std::lock_guard<std::mutex> lock(mutex_);
    slots_.clear();
}
}  // namespace krtu::detail
