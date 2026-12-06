#pragma once

// Server-side helpers. They exist only for server targets and the editor (UE_SERVER or WITH_EDITOR): a Game or Client target
// never sees this header's declarations, and the server key is never needed by one.
#if (defined(UE_SERVER) && UE_SERVER) || WITH_EDITOR

#include "CoreMinimal.h"
#include "KrtuworksCore/ServerBots.h"

#include <memory>

/**
 * The bot pool helper of this app on the engine's HTTP module. `ClientId` and `ClientSecret` are the app's server credential
 * (never put them in a file a client build holds). Blocks while it draws: call `draw` off the game thread.
 */
KRTUWORKS_API std::shared_ptr<krtu::ServerBots> MakeServerBots(const FString& Slug, const FString& ClientId, const FString& ClientSecret);

#endif
