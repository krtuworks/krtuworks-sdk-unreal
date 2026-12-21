#pragma once

#include <optional>

#include "KrtuworksCore/Ui.h"
#include "UiAge.h"
#include "UiContext.h"
#include "UiSignIn.h"

namespace krtu::detail
{
/// Makes sure someone is playing: the signed-in player, the guest on this device, or a new guest after the age screen.
class UiPlayers
{
public:
    UiPlayers(UiContext& context, UiSignIn& signIn, UiAge& age) : context_(context), signIn_(signIn), age_(age) {}

    /// Never throws for a failure: without an online player the result says so and the game keeps going offline.
    UiResult ensurePlayer();

private:
    UiResult guestFlow();
    /// The gate's reason to stay offline (maintenance, an update the game needs), when there is one.
    std::optional<ErrorScreen> gateProblem() const;

    UiContext& context_;
    UiSignIn& signIn_;
    UiAge& age_;
};
}  // namespace krtu::detail
