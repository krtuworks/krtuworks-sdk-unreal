#pragma once

#include "KrtuworksCore/Ui.h"
#include "UiContext.h"

namespace krtu::detail
{
/// The system browser: the waiting screen stays up while the SDK listens for the page's return.
class UiBrowserSignIn
{
public:
    explicit UiBrowserSignIn(UiContext& context) : context_(context) {}

    /// Signs in and returns the player; `external` stops it from outside (Cancelled); a failure is rethrown.
    Player run(const CancelToken& external);

private:
    UiContext& context_;
};
}  // namespace krtu::detail
