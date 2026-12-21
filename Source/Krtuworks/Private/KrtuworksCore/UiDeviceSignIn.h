#pragma once

#include "KrtuworksCore/Ui.h"
#include "UiContext.h"

namespace krtu::detail
{
/// A console's or TV's sign-in: a code, an address and a QR; a new code replaces the old on the same screen.
class UiDeviceSignIn
{
public:
    explicit UiDeviceSignIn(UiContext& context) : context_(context) {}

    /// Signs in and returns the player; `external` stops it from outside and Cancel on the screen does too (both throw Cancelled).
    Player run(const CancelToken& external);

private:
    UiContext& context_;
};
}  // namespace krtu::detail
