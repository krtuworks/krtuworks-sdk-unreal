#include "PlatformIdentitySignIn.h"

namespace krtu::detail
{
PlatformIdentitySignIn::PlatformIdentitySignIn(IdentityState& state, TokenEndpoint& endpoint) : state_(state), endpoint_(endpoint)
{
}

Player PlatformIdentitySignIn::signIn(const std::string& provider, const Json& proof)
{
    // A sign-in the player starts: from here a guest being made is not used (before any wait, as in the browser sign-in).
    state_.startIntent();
    std::int64_t epoch = 0;
    {
        auto lock = state_.lockIdentity();
        auto current = state_.meta();
        ++current.epoch;
        state_.saveMeta(current);
        epoch = current.epoch;
    }
    const auto answer = endpoint_.post({{"grant_type", std::string(platformIdentityGrant)},
                                        {"provider", provider},
                                        {"proof", proof.dump()},
                                        {"scope", std::string(Resolved::playerScope)},
                                        {"resource", std::string(Resolved::devResource)}});
    if (answer.status != 200) throw wire::errorOf(answer);
    Player made;
    {
        auto lock = state_.lockIdentity();
        auto current = state_.meta();
        if (current.epoch != epoch) throw Error("context_changed", "Another sign-in started after this one; this one was not used.");
        const auto before = state_.loadTokens();
        const auto next = endpoint_.tokensFrom(answer, "account", before);
        // The tokens come first (the proof is spent): a record the store refuses is owed.
        state_.adopt(next);
        state_.saveSignInRecord(current);
        made = IdentityState::playerOf(next);
    }
    state_.emit(IdentityChange{"signed_in", made, false, false, std::nullopt, std::nullopt, std::nullopt});
    return made;
}
}  // namespace krtu::detail
