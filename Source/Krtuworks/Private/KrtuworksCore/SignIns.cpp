#include "SignIns.h"

namespace krtu::detail
{
SignIns::SignIns(Identity& identity, EventQueue& events, std::shared_ptr<IPlatformIdentityBridge> bridge, bool ticketOn, const CancelToken& stop)
    : identity_(identity), events_(events), bridge_(std::move(bridge)), ticketOn_(ticketOn), stop_(stop)
{
}

Player SignIns::guest(const std::optional<std::string>& birthDate, const std::optional<std::string>& acceptedTerms)
{
    return identity_.signInAsGuest(birthDate, acceptedTerms, ticketOn_);
}

Player SignIns::browser(const std::function<void(const std::string& url)>& openBrowser, const CancelToken& cancel, bool carryGuest)
{
    events_.persist();
    return identity_.signInWithBrowser(openBrowser, cancel, carryGuest);
}

Player SignIns::app(const Identity::Authenticate& authenticate, const CancelToken& cancel, bool carryGuest)
{
    events_.persist();
    return identity_.signInWithApp(authenticate, cancel, carryGuest);
}

PlatformIdentityProof SignIns::proof()
{
    if (!bridge_) throw Error("platform_identity_unavailable", "This build has no game identity bridge.");
    auto made = bridge_->getProof(stop_);
    if (!made) throw Error("platform_identity_unavailable", "The player is not signed in to the game service on this device.");
    return *made;
}

Player SignIns::platform()
{
    const auto made = proof();
    events_.persist();
    return identity_.signInWithPlatform(made.provider, made.proof);
}
}  // namespace krtu::detail
