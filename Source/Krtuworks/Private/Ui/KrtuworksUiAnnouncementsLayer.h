#pragma once

#include "Containers/Ticker.h"
#include "CoreMinimal.h"
#include "KrtuworksAnnouncementSession.h"
#include "KrtuworksCore/Ui.h"
#include "KrtuworksUiPending.h"
#include "Widgets/SWidget.h"

#include <functional>
#include <memory>
#include <optional>

struct FKrtuworksUiLook;
class FKrtuworksUiInput;

/** The launch window or the "Announcements" section on the viewport, and the SDK thread's call that waits for it to close. */
class FKrtuworksAnnouncementsLayer : public std::enable_shared_from_this<FKrtuworksAnnouncementsLayer>
{
public:
	/** `Noticed` shows a line in the corner (a page that went away). */
	FKrtuworksAnnouncementsLayer(std::shared_ptr<FKrtuworksUiLook> InLook, std::shared_ptr<FKrtuworksUiInput> InInput, std::function<void(const FString&)> InNoticed)
		: Look(std::move(InLook)), Input(std::move(InInput)), Noticed(std::move(InNoticed))
	{
	}

	/** An SDK thread asks for the window or the section: blocks until the player closes it. */
	std::optional<krtu::AnnouncementAction> Ask(krtu::AnnouncementScreen Screen, bool bInbox, bool bStale);
	/** Game thread: takes the window or the section down and answers the waiting call. */
	void Close(const std::optional<krtu::AnnouncementAction>& Action);

private:
	/** Game thread: puts the window (after its first picture, at most FirstPictureSeconds) or the section up. */
	void Open(const std::shared_ptr<krtu::AnnouncementScreen>& Screen, const std::shared_ptr<FPendingAction>& Pending, bool bInbox, bool bStale);
	void OpenInbox(const std::shared_ptr<krtu::AnnouncementScreen>& Screen, const std::shared_ptr<FPendingAction>& Pending, bool bStale);
	void OpenWindow(const std::shared_ptr<krtu::AnnouncementScreen>& Screen, const std::shared_ptr<FPendingAction>& Pending);
	/** What a widget calls when it ends: the layer comes down on the next turn, not while the widget is still handling its own event. */
	FKrtuworksAnnouncementEnded EndedFor(const std::shared_ptr<FPendingAction>& Pending);
	FKrtuworksAnnouncementNotice NoticeLine();
	void ShowLayer(const TSharedRef<SWidget>& Widget);

	std::shared_ptr<FKrtuworksUiLook> Look;
	std::shared_ptr<FKrtuworksUiInput> Input;
	std::function<void(const FString&)> Noticed;
	TSharedPtr<SWidget> Layer;
	std::shared_ptr<FPendingAction> Waiting;
	std::function<void()> Dispose;
	FTSTicker::FDelegateHandle Timer;
};
