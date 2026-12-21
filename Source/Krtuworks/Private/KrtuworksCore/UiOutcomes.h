#pragma once

#include "KrtuworksCore/Ui.h"
#include "UiContext.h"

namespace krtu::detail
{
UiResult signedIn(const Player& player);
UiResult offline(UiOfflineReason reason);
UiResult cancelled();
/// Shows `shown` (nothing to retry) and ends offline: the game keeps going on this device all the same when nobody could be shown the message.
UiResult failOffline(UiContext& context, const ErrorScreen& shown);
}  // namespace krtu::detail
