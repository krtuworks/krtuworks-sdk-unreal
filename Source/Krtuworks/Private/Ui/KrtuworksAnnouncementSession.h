#pragma once

#include "CoreMinimal.h"
#include "KrtuworksCore/Types.h"

#include <memory>
#include <optional>
#include <string>

DECLARE_DELEGATE_OneParam(FKrtuworksAnnouncementEnded, const std::optional<krtu::AnnouncementAction>&);
DECLARE_DELEGATE_OneParam(FKrtuworksAnnouncementNotice, const FString&);

/**
 * The core's announcement screen behind a widget and how the widget's life ends: the widget draws, this asks the core
 * (off the game thread, the calls block) and resolves the widget's `OnEnded` once. Game thread.
 */
class FKrtuworksAnnouncementSession
{
public:
	/** `OnDisposed` runs when the widget lets go of the screen (whether it ended or the host removed it). */
	FKrtuworksAnnouncementSession(std::shared_ptr<krtu::AnnouncementScreen> InScreen, FKrtuworksAnnouncementEnded InOnEnded, TFunction<void()> InOnDisposed);

	const std::shared_ptr<krtu::AnnouncementScreen>& Screen() const { return Screen_; }
	bool Ended() const { return bEnded; }

	/** `Changed` runs on the game thread whenever the screen's announcements change. */
	void WatchChanges(TFunction<void()> Changed);
	/** The player is on page (or announcement) `Id`. */
	void ShowAsync(const std::string& Id);
	/** Presses `Id`'s button off the game thread; `Done` gets the action on the game thread. */
	void PressAsync(const FString& Id, TFunction<void(const std::optional<krtu::AnnouncementAction>&)> Done);
	/** The outcome of a press: true when it ended the screen (an action to follow, or the screen closed under it). */
	bool Settle(const std::optional<krtu::AnnouncementAction>& Action);
	/** Closes the screen and ends the widget with nothing. */
	void Close();
	/** Ends the widget with `Action` (once). */
	void Finish(const std::optional<krtu::AnnouncementAction>& Action);
	/** Detaches from the screen without closing it. */
	void Dispose();

private:
	std::shared_ptr<krtu::AnnouncementScreen> Screen_;
	FKrtuworksAnnouncementEnded OnEnded;
	TFunction<void()> OnDisposed;
	bool bEnded = false;
};
