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

/** What the "Announcements" section shows now and what its parts call back. */
struct FKrtuworksInboxView
{
	std::shared_ptr<FKrtuworksUiLook> Look;
	std::vector<krtu::AnnouncementItem> Items;
	/** The announcement read in full (an index into `Items`); -1 shows the list. */
	int32 OpenedAt = -1;
	TSharedPtr<FKrtuworksAnnouncementPictures> Pictures;
	/** The ids the player has read: the others have a bold title and the unread dot. */
	TSet<FString> Read;
	/** The row that takes focus when the list is drawn again (the one the player came back from). */
	FString LastRow;
	/** The announcement whose button waits for the server. */
	FString Busy;
	/** The kept copy is on show: "May be out of date" over the list. */
	bool bShowStale = false;
	/** The opened announcement's button, as for the window. */
	std::optional<krtu::AnnouncementButton> Button;
	bool bOff = false;
	bool bPad = false;
	TFunction<float()> ScreenHeight;
	/** Whether the player is moving with keys or a controller (the focused row shows its ring). */
	TFunction<bool()> ByKeys;
	TFunction<void(const FString&)> OnOpenItem;
	TFunction<void(const FString&)> OnPress;
	FKrtuworksPress OnBack;
	FKrtuworksPress OnClose;
};

/** The section and the control that takes focus first. */
struct FKrtuworksInboxBuilt
{
	TSharedRef<SWidget> Root;
	TSharedPtr<SWidget> Focus;
};

namespace KrtuworksAnnouncementInboxDraw
{
	/** One column: the head, the list (or one announcement in full), over a dimmed backdrop. */
	FKrtuworksInboxBuilt Build(const FKrtuworksInboxView& View);
}
