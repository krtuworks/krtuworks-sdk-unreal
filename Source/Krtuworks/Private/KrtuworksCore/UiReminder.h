#pragma once

#include <atomic>

#include "UiContext.h"
#include "UiSignIn.h"

namespace krtu::detail
{
/// The "link a Krtuworks ID" prompt for a guest.
class UiReminder
{
public:
    UiReminder(UiContext& context, UiSignIn& signIn) : context_(context), signIn_(signIn) {}

    /// Link starts the sign-in. One at a time; nothing for an account, nothing while another screen flow is up.
    void remind();

private:
    UiContext& context_;
    UiSignIn& signIn_;
    std::atomic<bool> reminding_{false};
};
}  // namespace krtu::detail
