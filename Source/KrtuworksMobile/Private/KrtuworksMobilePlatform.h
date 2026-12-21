#pragma once

#include "CoreMinimal.h"
#include "KrtuworksSubsystem.h"

class UKrtuworksMobileSettings;

/** What differs per platform (Private/<Platform>/): the bridges the settings switched on. */
namespace KrtuworksMobile
{
	FKrtuworksMobileBridges MakeBridges(const UKrtuworksMobileSettings& Settings);
}
