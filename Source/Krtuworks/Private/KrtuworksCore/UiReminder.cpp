#include "UiReminder.h"

namespace krtu::detail
{
void UiReminder::remind()
{
    if (!context_.options().linkReminder) return;
    const auto player = context_.client().player();
    if (!player || player->kind != PlayerKind::Guest || reminding_.exchange(true)) return;
    struct Reset
    {
        std::atomic<bool>& flag;
        ~Reset() { flag.store(false); }
    } reset{reminding_};
    {
        // Another screen flow is up: the prompt would only pile on it.
        std::unique_lock<std::recursive_mutex> lock(context_.flow(), std::try_to_lock);
        if (!lock.owns_lock()) return;
    }
    if (context_.host().remind() == UiReminderAnswer::Link) signIn_.signIn(CancelToken());
}
}  // namespace krtu::detail
