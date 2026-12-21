#include "KrtuworksUiInput.h"

#include "Containers/Ticker.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "Framework/Application/SlateApplication.h"
#include "KrtuworksUiLook.h"
#include "Widgets/SViewport.h"

void FKrtuworksUiInput::Take(const void* Holder, const TSharedPtr<SWidget>& Target)
{
	Targets.Add(Holder, Target);
	const krtu::detail::InputHolders::Change Change = Holders.take(Holder);
	if (Change.step == krtu::detail::InputHolders::Step::Grab)
	{
		Player.Reset();
		if (UWorld* World = GEngine->GameViewport->GetWorld())
		{
			if (APlayerController* Controller = GEngine->GetFirstLocalPlayerController(World))
			{
				Player = Controller;
				Remember(*Controller);
			}
		}
	}
	Give(Target);
}

void FKrtuworksUiInput::Release(const void* Holder)
{
	Targets.Remove(Holder);
	const krtu::detail::InputHolders::Change Change = Holders.release(Holder);
	if (Change.step == krtu::detail::InputHolders::Step::None)
	{
		return;
	}
	if (Change.step == krtu::detail::InputHolders::Step::Hand)
	{
		Give(Targets.FindRef(Change.holder).Pin());
		return;
	}
	if (APlayerController* Controller = Player.Get())
	{
		GiveBack(*Controller);
	}
	Player.Reset();
	Targets.Reset();
	FocusBefore.Reset();
}

std::optional<KrtuworksInputMode::EMode> FKrtuworksUiInput::ReadInputMode(const APlayerController& Controller)
{
	UGameViewportClient* Viewport = Controller.GetWorld() != nullptr ? Controller.GetWorld()->GetGameViewport() : nullptr;
	if (Viewport == nullptr)
	{
		return std::nullopt;
	}
	const EMouseCaptureMode Capture = Viewport->GetMouseCaptureMode();
	const bool bCapturesPermanently = Capture == EMouseCaptureMode::CapturePermanently || Capture == EMouseCaptureMode::CapturePermanently_IncludingInitialMouseDown;
	return KrtuworksInputMode::FromViewport(Viewport->IgnoreInput(), bCapturesPermanently, Capture == EMouseCaptureMode::NoCapture);
}

void FKrtuworksUiInput::Remember(APlayerController& Controller)
{
	bCursorBefore = Controller.bShowMouseCursor;
	const std::optional<KrtuworksInputMode::EMode> Read = ReadInputMode(Controller);
	ModeBefore = KrtuworksInputMode::Resolve(Look ? Look->InputModeAfter : std::nullopt, Read, bCursorBefore);
	FocusBefore.Reset();
	if (ModeBefore != KrtuworksInputMode::EMode::GameOnly && FSlateApplication::IsInitialized())
	{
		// A menu that had the input has a widget that had the focus; the game's own viewport is not one to give it back to.
		const TSharedPtr<SWidget> Focused = FSlateApplication::Get().GetUserFocusedWidget(0);
		const TSharedPtr<SViewport> Viewport = GEngine->GameViewport != nullptr ? GEngine->GameViewport->GetGameViewportWidget() : nullptr;
		if (Focused.IsValid() && Focused.Get() != Viewport.Get())
		{
			FocusBefore = Focused;
		}
	}
}

void FKrtuworksUiInput::GiveBack(APlayerController& Controller)
{
	Controller.SetShowMouseCursor(bCursorBefore);
	const TSharedPtr<SWidget> Focus = FocusBefore.Pin();
	switch (ModeBefore)
	{
	case KrtuworksInputMode::EMode::GameOnly:
		Controller.SetInputMode(FInputModeGameOnly());
		break;
	case KrtuworksInputMode::EMode::GameAndUI:
	{
		FInputModeGameAndUI Mode;
		Mode.SetWidgetToFocus(Focus);
		Controller.SetInputMode(Mode);
		break;
	}
	case KrtuworksInputMode::EMode::UIOnly:
	{
		FInputModeUIOnly Mode;
		Mode.SetWidgetToFocus(Focus);
		Controller.SetInputMode(Mode);
		break;
	}
	}
	if (!FSlateApplication::IsInitialized())
	{
		return;
	}
	if (ModeBefore == KrtuworksInputMode::EMode::GameOnly || !Focus.IsValid())
	{
		FSlateApplication::Get().SetAllUserFocusToGameViewport();
	}
	else
	{
		FSlateApplication::Get().SetUserFocus(0, Focus, EFocusCause::SetDirectly);
	}
}

void FKrtuworksUiInput::Give(const TSharedPtr<SWidget>& Target)
{
	if (APlayerController* Controller = Player.Get())
	{
		Controller->SetShowMouseCursor(true);
		FInputModeUIOnly Mode;
		Mode.SetWidgetToFocus(Target);
		Controller->SetInputMode(Mode);
	}
	Focus(Target);
}

void FKrtuworksUiInput::Focus(const TSharedPtr<SWidget>& Target)
{
	if (!Target.IsValid() || !FSlateApplication::IsInitialized())
	{
		return;
	}
	FSlateApplication::Get().SetUserFocus(0, Target, EFocusCause::SetDirectly);
	const TWeakPtr<SWidget> WeakTarget = Target;
	FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([WeakTarget](float) {
		if (const TSharedPtr<SWidget> Held = WeakTarget.Pin())
		{
			if (FSlateApplication::IsInitialized())
			{
				FSlateApplication::Get().SetUserFocus(0, Held, EFocusCause::SetDirectly);
			}
		}
		return false;
	}));
}
