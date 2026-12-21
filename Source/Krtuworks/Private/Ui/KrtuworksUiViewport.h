#pragma once

#include "CoreMinimal.h"
#include "Widgets/SWidget.h"

class SWidget;

/** The game viewport the screens are put on: they sit above the game's own widgets, the corner cards under them. */
namespace KrtuworksUiViewport
{
	constexpr int32 ScreenOrder = 20000;
	constexpr int32 CornerOrder = 19000;

	/** Whether there is a viewport to put a widget on. */
	bool Exists();
	void Add(const TSharedRef<SWidget>& Widget, int32 Order);
	/** Takes `Widget` off; nothing when there is no viewport. */
	void Remove(const TSharedRef<SWidget>& Widget);
}
