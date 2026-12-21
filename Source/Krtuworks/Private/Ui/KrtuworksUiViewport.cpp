#include "KrtuworksUiViewport.h"

#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"

namespace KrtuworksUiViewport
{
	bool Exists()
	{
		return GEngine != nullptr && GEngine->GameViewport != nullptr;
	}

	void Add(const TSharedRef<SWidget>& Widget, int32 Order)
	{
		GEngine->GameViewport->AddViewportWidgetContent(Widget, Order);
	}

	void Remove(const TSharedRef<SWidget>& Widget)
	{
		if (Exists())
		{
			GEngine->GameViewport->RemoveViewportWidgetContent(Widget);
		}
	}
}
