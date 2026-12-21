#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "InputHolders.h"
#include "KrtuworksInputMode.h"
#include "Widgets/SWidget.h"

#include <memory>

class SWidget;
struct FKrtuworksUiLook;

/** The keyboard, the gamepad and the cursor while screens are up. Each screen takes it when it opens and releases it when it closes, in either order; the newest has it, and the game gets it back, as it was, with the last release. Game thread. */
class FKrtuworksUiInput
{
public:
	explicit FKrtuworksUiInput(std::shared_ptr<FKrtuworksUiLook> InLook) : Look(std::move(InLook)) {}

	/** `Target` has the keyboard and the gamepad (and the cursor) until `Holder` releases or a newer holder takes. */
	void Take(const void* Holder, const TSharedPtr<SWidget>& Target);
	void Release(const void* Holder);

	/** Focus goes to `Target`, now and again once the widget has joined the window's layout on the next frame. */
	static void Focus(const TSharedPtr<SWidget>& Target);

private:
	/** The cursor, the UI-only input mode and the focus go to `Target`. */
	void Give(const TSharedPtr<SWidget>& Target);

	/** The mode the game viewport's input settings amount to, when they amount to one of the three. */
	static std::optional<KrtuworksInputMode::EMode> ReadInputMode(const APlayerController& Controller);
	/** The input mode before the first screen took it, as far as it can be known: see `KrtuworksInputMode`. */
	void Remember(APlayerController& Controller);
	/** The game gets the input back in the mode `Remember` settled on. */
	void GiveBack(APlayerController& Controller);

	std::shared_ptr<FKrtuworksUiLook> Look;
	krtu::detail::InputHolders Holders;
	TMap<const void*, TWeakPtr<SWidget>> Targets;
	TWeakObjectPtr<APlayerController> Player;
	bool bCursorBefore = false;
	KrtuworksInputMode::EMode ModeBefore = KrtuworksInputMode::EMode::GameOnly;
	/** What had the keyboard and the gamepad before, when it was a widget of the game's own (a main menu). */
	TWeakPtr<SWidget> FocusBefore;
};
