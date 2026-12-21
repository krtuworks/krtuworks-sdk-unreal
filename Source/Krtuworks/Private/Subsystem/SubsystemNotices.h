#pragma once

#include "KrtuworksSubsystem.h"

#include <memory>

class FKrtuworksUiSlot;

namespace KrtuworksSubsystemParts
{
	/** Hands the core's notices (identity, merge, reminder, fixes, Steam) to the subsystem's delegates on the game thread. */
	void InstallNotices(UKrtuworksSubsystem& Subsystem, const std::shared_ptr<krtu::Client>& Client, const std::shared_ptr<FKrtuworksUiSlot>& Slot);
}
