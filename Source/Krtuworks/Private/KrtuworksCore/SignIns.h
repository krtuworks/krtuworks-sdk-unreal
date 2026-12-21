#pragma once

#include <functional>
#include <memory>
#include <optional>
#include <string>

#include "Events.h"
#include "Identity.h"

namespace krtu::detail
{
/// The ways the app signs a player in, as the client offers them: the guest (through the platform's ticket when it gives
/// one), the browser, the phone's authentication session, and the game identity's proof. The events waiting in memory
/// are kept first where another player may come in. No state and no lock of its own.
class SignIns
{
public:
    /// `ticketOn`: the platform gives a ticket that proves who plays. `bridge` is the game identity bridge of a phone build (null elsewhere).
    SignIns(Identity& identity, EventQueue& events, std::shared_ptr<IPlatformIdentityBridge> bridge, bool ticketOn, const CancelToken& stop);

    Player guest(const std::optional<std::string>& birthDate, const std::optional<std::string>& acceptedTerms);
    Player browser(const std::function<void(const std::string& url)>& openBrowser, const CancelToken& cancel, bool carryGuest);
    Player app(const Identity::Authenticate& authenticate, const CancelToken& cancel, bool carryGuest);
    /// Signs in as the Krtuworks ID the game identity is linked to. Throws `platform_identity_unavailable` without a bridge or a signed-in game identity.
    Player platform();
    /// Whether this build has a game identity bridge.
    bool hasBridge() const { return bridge_ != nullptr; }

private:
    PlatformIdentityProof proof();

    Identity& identity_;
    EventQueue& events_;
    std::shared_ptr<IPlatformIdentityBridge> bridge_;
    bool ticketOn_;
    CancelToken stop_;
};
}  // namespace krtu::detail
