#pragma once

#include "CoreMinimal.h"
#include "KrtuworksCore/Types.h"
#include "SKrtuworksParts.h"
#include "Widgets/SWidget.h"

#include <memory>
#include <optional>
#include <vector>

struct FKrtuworksUiLook;
class FKrtuworksAnnouncementPictures;

/** What the launch window shows now and what its parts call back. */
struct FKrtuworksWindowView
{
	std::shared_ptr<FKrtuworksUiLook> Look;
	std::vector<krtu::AnnouncementItem> Items;
	/** The page on show (an index into `Items`). */
	int32 At = 0;
	TSharedPtr<FKrtuworksAnnouncementPictures> Pictures;
	/** The button to draw for the page: none after its end; `bOff` when it could not be confirmed (shown off, with the stale line). */
	std::optional<krtu::AnnouncementButton> Button;
	bool bOff = false;
	/** The page whose button waits for the server. */
	FString Busy;
	/** The line that says a page went away. */
	FString Notice;
	bool bPad = false;
	TFunction<float()> ScreenHeight;
	TFunction<void(int32)> OnGo;
	FKrtuworksPress OnPress;
	FKrtuworksPress OnClose;
};

namespace KrtuworksAnnouncementWindowDraw
{
	/** The window: one card over a dimmed backdrop, the page on show, its one button, the pager. */
	TSharedRef<SWidget> Build(const FKrtuworksWindowView& View);
}
