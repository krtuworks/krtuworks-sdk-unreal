#pragma once

#include "CoreMinimal.h"
#include "KrtuworksCore/Client.h"

#include <optional>
#include <string>

namespace KrtuworksSubsystemParts
{
	/** The trimmed text cut to `Max` characters, or nothing when it is empty. */
	std::optional<std::string> Clip(const FString& Text, int32 Max);

	/** What the device reports about itself, for the session. */
	krtu::DeviceInfo DeviceDescription();

	/** Whether the game runs on a console. */
	bool IsConsole();
}
