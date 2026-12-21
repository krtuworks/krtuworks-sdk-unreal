#include "UiOutcomes.h"

#include "UiScreens.h"

namespace krtu::detail
{
UiResult signedIn(const Player& player)
{
    UiResult result;
    result.status = UiStatus::SignedIn;
    result.player = player;
    return result;
}

UiResult offline(UiOfflineReason reason)
{
    UiResult result;
    result.status = UiStatus::Offline;
    result.reason = reason;
    return result;
}

UiResult cancelled()
{
    UiResult result;
    result.status = UiStatus::Cancelled;
    return result;
}

UiResult failOffline(UiContext& context, const ErrorScreen& shown)
{
    try
    {
        context.ask(messageScreen(shown.message, false));
    }
    catch (const UiHostClosed&)
    {
        // Nobody could be shown the message: the game keeps going offline all the same.
    }
    return offline(UiOfflineReason::Unavailable);
}
}  // namespace krtu::detail
