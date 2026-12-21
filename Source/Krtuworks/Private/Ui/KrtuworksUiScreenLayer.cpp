#include "KrtuworksUiScreenLayer.h"

#include "KrtuworksUiInput.h"
#include "KrtuworksUiViewport.h"
#include "Ui/KrtuworksUiLook.h"

void FKrtuworksScreenLayer::Open(const krtu::UiScreen& Screen, const std::shared_ptr<FPendingAnswer>& Pending)
{
	if (Waiting && Waiting != Pending)
	{
		Waiting->Set(krtu::UiAnswer());
	}
	Waiting = Pending;
	if (!KrtuworksUiViewport::Exists())
	{
		UE_LOG(LogKrtuworks, Warning, TEXT("Krtuworks: no game viewport to show a screen on."));
		Pending->Set(krtu::UiAnswer());
		return;
	}
	if (Overlay.IsValid() && OverlayKind == Screen.kind)
	{
		Overlay->SetScreen(Screen);
		FocusOverlay();
		return;
	}
	Remove();
	OverlayKind = Screen.kind;
	std::weak_ptr<FKrtuworksScreenLayer> Weak = weak_from_this();
	Overlay = SNew(SKrtuworksScreen).Look(Look).Screen(Screen).OnAnswer(FKrtuworksScreenAnswer::CreateLambda([Weak](const krtu::UiAnswer& Answer) {
		if (const std::shared_ptr<FKrtuworksScreenLayer> Self = Weak.lock())
		{
			// The question being asked now; once answered, a second press before the controller closes the screen is not another answer.
			if (Self->Waiting)
			{
				Self->Waiting->Set(Answer);
			}
		}
	}));
	KrtuworksUiViewport::Add(Overlay.ToSharedRef(), KrtuworksUiViewport::ScreenOrder);
	Input->Take(this, FocusTarget());
}

void FKrtuworksScreenLayer::Update(const krtu::UiScreen& Screen)
{
	if (Overlay.IsValid())
	{
		Overlay->SetScreen(Screen);
		FocusOverlay();
	}
}

void FKrtuworksScreenLayer::Remove()
{
	if (!Overlay.IsValid())
	{
		return;
	}
	KrtuworksUiViewport::Remove(Overlay.ToSharedRef());
	Overlay.Reset();
	Input->Release(this);
}

void FKrtuworksScreenLayer::DismissWaiting()
{
	if (Waiting)
	{
		Waiting->Set(krtu::UiAnswer());
		Waiting.reset();
	}
}

TSharedPtr<SWidget> FKrtuworksScreenLayer::FocusTarget() const
{
	return Overlay->GetInitialFocus().IsValid() ? Overlay->GetInitialFocus() : TSharedPtr<SWidget>(Overlay);
}

void FKrtuworksScreenLayer::FocusOverlay()
{
	if (Overlay.IsValid())
	{
		FKrtuworksUiInput::Focus(FocusTarget());
	}
}
