#pragma once

#include "KrtuworksSubsystem.h"

#include <memory>
#include <string>

class FKrtuworksCrashWatch;

namespace KrtuworksSubsystemParts
{
	/** Starts the engine's side of crash reports for `Platform`; its reports go to the core through the subsystem's run helper. */
	std::shared_ptr<FKrtuworksCrashWatch> StartCrashWatch(UKrtuworksSubsystem& Subsystem, const std::shared_ptr<krtu::Client>& Client, const std::string& Platform);
}
