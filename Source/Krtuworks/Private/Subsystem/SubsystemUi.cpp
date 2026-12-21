#include "KrtuworksSubsystem.h"

#include "Async/Async.h"
#include "Internationalization/Culture.h"
#include "Internationalization/Internationalization.h"
#include "KrtuworksConvert.h"
#include "KrtuworksPlatform.h"
#include "Subsystem/SubsystemDevice.h"
#include "Ui/KrtuworksUiHost.h"
#include "Ui/KrtuworksUiLook.h"

using KrtuworksConvert::ToFString;
using KrtuworksConvert::ToStd;
using KrtuworksSubsystemParts::Clip;
using KrtuworksSubsystemParts::IsConsole;

namespace
{
	/** The mode the settings say; consoles sign in with a code, iOS and Android with the system sheet, everything else with the browser. */
	krtu::UiSignInMode ResolveSignInMode(EKrtuworksSignInMode Mode)
	{
		switch (Mode)
		{
		case EKrtuworksSignInMode::Browser:
			return krtu::UiSignInMode::Browser;
		case EKrtuworksSignInMode::App:
			return krtu::UiSignInMode::App;
		case EKrtuworksSignInMode::Device:
			return krtu::UiSignInMode::Device;
		case EKrtuworksSignInMode::None:
			return krtu::UiSignInMode::None;
		default:
			if (KrtuworksPlatform::SignsInOnPhone())
			{
				return krtu::UiSignInMode::App;
			}
			return IsConsole() ? krtu::UiSignInMode::Device : krtu::UiSignInMode::Browser;
		}
	}

	/** The mode the project chose to hand back after the screens; nothing for Automatic. */
	std::optional<KrtuworksInputMode::EMode> ResolveInputModeAfter(EKrtuworksInputModeAfter Mode)
	{
		switch (Mode)
		{
		case EKrtuworksInputModeAfter::GameOnly:
			return KrtuworksInputMode::EMode::GameOnly;
		case EKrtuworksInputModeAfter::GameAndUI:
			return KrtuworksInputMode::EMode::GameAndUI;
		case EKrtuworksInputModeAfter::UIOnly:
			return KrtuworksInputMode::EMode::UIOnly;
		case EKrtuworksInputModeAfter::Automatic:
			break;
		}
		return std::nullopt;
	}

	FKrtuworksScreenResult ToScreenResult(const krtu::UiResult& Result)
	{
		FKrtuworksScreenResult Out;
		Out.bSignedIn = Result.status == krtu::UiStatus::SignedIn;
		Out.bCancelled = Result.status == krtu::UiStatus::Cancelled;
		if (Result.status == krtu::UiStatus::Offline)
		{
			Out.OfflineReason = Result.reason == krtu::UiOfflineReason::Underage ? TEXT("underage") : TEXT("unavailable");
		}
		Out.Player = KrtuworksConvert::ToPlayer(Result.player);
		return Out;
	}

	FKrtuworksScreenResult Unavailable()
	{
		FKrtuworksScreenResult Out;
		Out.OfflineReason = TEXT("unavailable");
		return Out;
	}
}

void UKrtuworksSubsystem::BuildUi()
{
	if (!Client || !UiStore)
	{
		return;
	}
	const UKrtuworksSettings& Settings = *GetDefault<UKrtuworksSettings>();
	if (!UiSlot)
	{
		UiSlot = std::make_shared<FKrtuworksUiSlot>();
	}
	if (!UiLook)
	{
		UiLook = std::make_shared<FKrtuworksUiLook>();
		UiLook->Theme = Settings.Theme;
		UiLook->Scale = Settings.UiScale;
		for (const TPair<FName, FText>& Override : Settings.TextOverrides)
		{
			UiLook->Texts[ToStd(Override.Key.ToString())] = ToStd(Override.Value.ToString());
		}
		UiLook->InputModeAfter = ResolveInputModeAfter(Settings.InputModeAfterScreens);
		UiLook->bControllerHints = Settings.ControllerHints == EKrtuworksControllerHints::Always || (Settings.ControllerHints == EKrtuworksControllerHints::Automatic && IsConsole());
	}
	if (!UiHost)
	{
		UiHost = KrtuworksUi::MakeSlateHost(UiLook);
	}
	krtu::UiOptions Options;
	Options.texts = UiLook->Texts;
	Options.locale = ToStd(FInternationalization::Get().GetCurrentLanguage()->GetName());
	Options.guests = Settings.bGuests;
	Options.linkReminder = Settings.bLinkReminder;
	Options.askAfterCrash = Settings.bAskAfterCrash;
	Options.platformSaveConflicts = Settings.bPlatformSaveConflicts;
	Options.signInMode = ResolveSignInMode(Settings.SignInMode);
	Options.openUrl = [](const std::string& Url) {
		// The browser opens from the game thread (macOS and Android want it there).
		AsyncTask(ENamedThreads::GameThread, [Address = ToFString(Url)]() { FPlatformProcess::LaunchURL(*Address, nullptr, nullptr); });
	};
	Options.authenticate = &KrtuworksPlatform::AuthenticateOnPhone;
	Options.deviceName = Clip(FPlatformMisc::GetDeviceMakeAndModel(), 60);
	const std::shared_ptr<FKrtuworksUiSlot> Slot = UiSlot;
	Options.describeSave = [Slot](const std::string& SlotKey, const std::string& Bytes) { return Slot->Describe(SlotKey, Bytes); };
	Options.memory = UiStore;
	UiSlot->Set(std::make_shared<krtu::UiController>(Client, UiHost, std::move(Options)));
}

void UKrtuworksSubsystem::RunUi(TFunction<krtu::UiResult(krtu::UiController&)> Work, TFunction<void(const FKrtuworksScreenResult&)> OnDone)
{
	const std::shared_ptr<krtu::UiController> Ui = UiSlot ? UiSlot->Get() : nullptr;
	if (!Ui)
	{
		OnDone(Unavailable());
		return;
	}
	RunFor<krtu::UiResult>(
		[](const krtu::UiResult& Result) { return Result.player ? Result.player->subject : std::string(); },
		[Ui, Work = MoveTemp(Work)](krtu::Client&) { return Work(*Ui); },
		[OnDone](const krtu::UiResult& Result) { OnDone(ToScreenResult(Result)); },
		[OnDone](const FKrtuworksError& Error) {
			UE_LOG(LogKrtuworks, Warning, TEXT("Krtuworks: the ready-made screens stopped: %s (%s)"), *Error.Message, *Error.Code);
			OnDone(Unavailable());
		});
}

void UKrtuworksSubsystem::EnsurePlayer(TFunction<void(const FKrtuworksScreenResult&)> OnDone)
{
	const std::shared_ptr<FKrtuworksUiSlot> Slot = UiSlot;
	RunUi(
		[Slot](krtu::UiController& Ui) {
			const krtu::UiResult Result = Ui.ensurePlayer();
			if (Result.status == krtu::UiStatus::SignedIn)
			{
				// The question waits for the player's answer: not on this call's thread, so the game goes on.
				Async(EAsyncExecution::Thread, [Slot]() {
					if (const std::shared_ptr<krtu::UiController> Held = Slot ? Slot->Get() : nullptr)
					{
						Held->askAfterCrash();
					}
				});
			}
			return Result;
		},
		MoveTemp(OnDone));
}

void UKrtuworksSubsystem::SignInWithScreens(const krtu::CancelToken& Cancel, TFunction<void(const FKrtuworksScreenResult&)> OnDone)
{
	RunUi([Cancel](krtu::UiController& Ui) { return Ui.signIn(Cancel); }, MoveTemp(OnDone));
}

bool UKrtuworksSubsystem::IsSignInOffered() const
{
	const std::shared_ptr<krtu::UiController> Ui = UiSlot ? UiSlot->Get() : nullptr;
	return Ui && Ui->signInOffered();
}

std::shared_ptr<krtu::UiController> UKrtuworksSubsystem::GetUi() const
{
	return UiSlot ? UiSlot->Get() : nullptr;
}

void UKrtuworksSubsystem::ShowAnnouncements(TFunction<void(const TOptional<FKrtuworksAnnouncementAction>&)> OnDone)
{
	ShowAnnouncementScreen(false, MoveTemp(OnDone));
}

void UKrtuworksSubsystem::ShowAnnouncementInbox(TFunction<void(const TOptional<FKrtuworksAnnouncementAction>&)> OnDone)
{
	ShowAnnouncementScreen(true, MoveTemp(OnDone));
}

void UKrtuworksSubsystem::ShowAnnouncementScreen(bool bInbox, TFunction<void(const TOptional<FKrtuworksAnnouncementAction>&)> OnDone)
{
	const std::shared_ptr<krtu::UiController> Ui = UiSlot ? UiSlot->Get() : nullptr;
	if (!Ui)
	{
		OnDone(TOptional<FKrtuworksAnnouncementAction>());
		return;
	}
	// The screen waits for the player to close it: a thread of its own, the answer on the game thread.
	Async(EAsyncExecution::Thread, [Ui, bInbox, OnDone = MoveTemp(OnDone)]() mutable {
		std::optional<krtu::AnnouncementAction> Action;
		try
		{
			Action = bInbox ? Ui->showAnnouncementInbox() : Ui->showAnnouncements();
		}
		catch (const std::exception& Failure)
		{
			UE_LOG(LogKrtuworks, Warning, TEXT("Krtuworks: the announcements stopped: %s"), *ToFString(Failure.what()));
		}
		AsyncTask(ENamedThreads::GameThread, [Action, OnDone = MoveTemp(OnDone)]() {
			TOptional<FKrtuworksAnnouncementAction> Result;
			if (Action)
			{
				FKrtuworksAnnouncementAction Made;
				Made.Id = ToFString(Action->id);
				Made.Kind = ToFString(Action->kind);
				Made.Target = ToFString(Action->target);
				Result.Emplace(Made);
			}
			OnDone(Result);
		});
	});
}

void UKrtuworksSubsystem::SetUiScale(float Scale)
{
	if (UiLook)
	{
		UiLook->Scale = Scale;
	}
}

void UKrtuworksSubsystem::SetUiTheme(const FKrtuworksUiTheme& Theme)
{
	if (UiLook)
	{
		UiLook->Theme = Theme;
	}
}

void UKrtuworksSubsystem::SetUiText(FName Key, const FText& Text)
{
	if (!UiLook)
	{
		return;
	}
	const std::string Name = ToStd(Key.ToString());
	const std::string Value = ToStd(Text.ToString());
	if (Value.empty())
	{
		UiLook->Texts.erase(Name);
	}
	else
	{
		UiLook->Texts[Name] = Value;
	}
	// The controller words its own sentences (a ban's end, a save's time) from the same table: a new one takes over, a call in flight finishes with the old.
	BuildUi();
}

void UKrtuworksSubsystem::SetSaveDescriber(std::function<std::optional<krtu::SaveSummary>(const std::string&, const std::string&)> Describer)
{
	if (UiSlot)
	{
		UiSlot->SetDescriber(std::move(Describer));
	}
}
