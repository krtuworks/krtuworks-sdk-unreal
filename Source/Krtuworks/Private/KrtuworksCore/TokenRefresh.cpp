#include "TokenRefresh.h"

namespace krtu::detail
{
namespace
{
constexpr std::int64_t tokenRefreshEarlyMs = 60000;
}  // namespace

TokenRefresh::TokenRefresh(const Resolved& opts, Clock& clock, IdentityState& state, TokenEndpoint& endpoint, SessionEnds& ends, std::function<StoredTokens(const StoredTokens&)> guestAgain)
    : opts_(opts), clock_(clock), state_(state), endpoint_(endpoint), ends_(ends), guestAgain_(std::move(guestAgain))
{
}

std::string TokenRefresh::accessToken(bool force)
{
    return credentials(force).accessToken;
}

Credentials TokenRefresh::credentials(bool force)
{
    const auto held = state_.held();
    if (!held) throw SessionEnds::signedOut();
    const auto& t = *held;
    if (!force && t.accessExpiresAt - tokenRefreshEarlyMs > clock_.serverNowMs()) return Credentials{t.accessToken, t.subject};
    const auto used = t.accessToken;
    const auto next = refreshing_.run([this, &used] { return refresh(used); });
    return Credentials{next.accessToken, next.subject};
}

StoredTokens TokenRefresh::refresh(const std::string& usedAccess)
{
    auto lock = state_.lockIdentity();
    const auto stored = state_.loadTokens();
    if (!stored) ends_.signedOutElsewhere();
    if (stored->accessToken != usedAccess && stored->accessExpiresAt - tokenRefreshEarlyMs > clock_.serverNowMs())
    {
        // Another instance on the same store refreshed already: its answer is used, the token is not spent twice.
        state_.adoptFromAnotherInstance(*stored);
        return *stored;
    }
    {
        const auto current = state_.player();
        if (!current || current->subject != stored->subject) state_.adoptFromAnotherInstance(*stored);
    }
    if (!stored->refreshToken)
    {
        if (stored->kind == "guest") return guestAgain_(*stored);
        ends_.expired();
    }
    FormFields fields{{"grant_type", std::string("refresh_token")}, {"refresh_token", stored->refreshToken}};
    Answer answer;
    if (stored->via == "device")
    {
        answer = endpoint_.post(fields, "/v1/device/token", opts_.deviceClientId);
    }
    else
    {
        fields.emplace_back("resource", std::string(Resolved::devResource));
        answer = endpoint_.post(fields);
    }
    if (answer.status == 200)
    {
        auto next = endpoint_.tokensFrom(answer, stored->kind, stored, stored->via, true);
        state_.adopt(next);
        return next;
    }
    return refused(*stored, wire::errorOf(answer));
}

StoredTokens TokenRefresh::refused(const StoredTokens& stored, const Error& err)
{
    if (err.code() != "invalid_grant") throw err;
    // Another process sharing the store may have refreshed since this one read the tokens: the refresh token spent here says nothing about the newer
    // ones, which are the player's now and stay.
    const auto current = state_.loadTokens();
    if (current && current->subject == stored.subject && current->refreshToken != stored.refreshToken)
    {
        state_.adoptFromAnotherInstance(*current);
        return *current;
    }
    const auto why = refusalWhy(err);
    if (contains(why, "account_merged")) ends_.mergedLocked(stored.subject, std::nullopt);
    // A guest's deleted account is confirmed by its key (the grant that follows says so and drops the key); an account's ends here.
    if (stored.kind != "guest" && contains(why, "account_deleted")) ends_.deletedLocked(stored.subject, false, std::nullopt);
    // A frozen app keeps its grants: the same refresh token works again once it is resumed.
    if (contains(why, "app_suspended")) throw err;
    const bool banned = contains(why, "sanctioned");
    const bool pending = contains(why, "account_deletion_pending");
    // A guest keeps its tokens until its key has answered: a key that cannot be asked (offline, busy) loses nothing.
    if (stored.kind == "guest" && !banned && !pending) return guestAgain_(stored);
    state_.adopt(std::nullopt);
    if (banned) ends_.sanctioned();
    if (pending) ends_.deletionPending();
    ends_.endedBy(why);
}
}  // namespace krtu::detail
