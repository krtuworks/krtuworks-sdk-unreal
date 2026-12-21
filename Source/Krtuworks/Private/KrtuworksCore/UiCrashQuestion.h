#pragma once

#include <atomic>
#include <string>

#include "KrtuworksCore/Ui.h"
#include "UiContext.h"

namespace krtu::detail
{
/// The "What happened?" question after a crash.
class UiCrashQuestion
{
public:
    explicit UiCrashQuestion(UiContext& context) : context_(context) {}

    /// Asks in a corner what the player was doing and sends the answer as a CRASH bug report; once per crash, see UiController::askAfterCrash.
    UiCrashOutcome ask();

private:
    /// The form until it is sent or given up.
    UiCrashOutcome askForm(const std::string& owner, const CrashedLastTime& last);

    UiContext& context_;
    std::atomic<bool> asking_{false};
};
}  // namespace krtu::detail
