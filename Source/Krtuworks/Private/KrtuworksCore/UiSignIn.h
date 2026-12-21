#pragma once

#include "KrtuworksCore/Ui.h"
#include "UiBrowserSignIn.h"
#include "UiContext.h"
#include "UiDeviceSignIn.h"

namespace krtu::detail
{
/// Signs the player in with Krtuworks ID the way the mode says.
class UiSignIn
{
public:
    explicit UiSignIn(UiContext& context) : context_(context), browser_(context), device_(context) {}

    /// Whether signing in is offered (any mode but None).
    bool offered() const;
    /// A guest playing here is carried along. `cancel` stops it from outside (Cancelled). Offline when signing in is
    /// not offered or it failed (the error screen was shown).
    UiResult signIn(const CancelToken& cancel);

private:
    UiContext& context_;
    UiBrowserSignIn browser_;
    UiDeviceSignIn device_;
};
}  // namespace krtu::detail
