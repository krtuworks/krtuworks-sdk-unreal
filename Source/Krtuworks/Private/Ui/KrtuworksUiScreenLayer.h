#pragma once

#include "CoreMinimal.h"
#include "KrtuworksCore/Ui.h"
#include "KrtuworksUiPending.h"
#include "SKrtuworksScreen.h"
#include "Widgets/SWidget.h"

#include <memory>

struct FKrtuworksUiLook;
class FKrtuworksUiInput;

/** The one modal screen of the ready-made set on the viewport, and the question its player is answering. Game thread. */
class FKrtuworksScreenLayer : public std::enable_shared_from_this<FKrtuworksScreenLayer>
{
public:
	FKrtuworksScreenLayer(std::shared_ptr<FKrtuworksUiLook> InLook, std::shared_ptr<FKrtuworksUiInput> InInput) : Look(std::move(InLook)), Input(std::move(InInput)) {}

	/** Puts `Screen` up, or replaces what the open screen of its kind shows; `Pending` is answered by the player (or dismissed). */
	void Open(const krtu::UiScreen& Screen, const std::shared_ptr<FPendingAnswer>& Pending);
	/** Replaces what the open screen shows. */
	void Update(const krtu::UiScreen& Screen);
	void Remove();
	/** Answers the waiting question as dismissed. */
	void DismissWaiting();

private:
	TSharedPtr<SWidget> FocusTarget() const;
	void FocusOverlay();

	std::shared_ptr<FKrtuworksUiLook> Look;
	std::shared_ptr<FKrtuworksUiInput> Input;
	TSharedPtr<SKrtuworksScreen> Overlay;
	krtu::UiScreenKind OverlayKind = krtu::UiScreenKind::Error;
	std::shared_ptr<FPendingAnswer> Waiting;
};
