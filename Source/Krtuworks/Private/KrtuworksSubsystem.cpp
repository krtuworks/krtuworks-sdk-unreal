#include "KrtuworksSubsystem.h"

#include "Async/Async.h"
#include "GeneralProjectSettings.h"
#include "GenericPlatform/GenericApplication.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformTime.h"
#include "Internationalization/Culture.h"
#include "Internationalization/Internationalization.h"
#include "Kismet/GameplayStatics.h"
#include "KrtuworksConvert.h"
#include "KrtuworksCrashWatch.h"
#include "KrtuworksScreenshot.h"
#include "KrtuworksHandOff.h"
#include "KrtuworksTurns.h"
#include "KrtuworksCore/Store.h"
#include "KrtuworksCore/Validator.h"
#include "KrtuworksPlatform.h"
#include "KrtuworksSettings.h"
#include "Misc/CoreDelegates.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Ui/KrtuworksUiHost.h"
#include "Ui/KrtuworksUiLook.h"
#include "UnrealHttpTransport.h"

#include <chrono>
#include <future>
#include <thread>

using KrtuworksConvert::ToFString;
using KrtuworksConvert::ToStd;

namespace
{
	TFunction<std::shared_ptr<krtu::PlatformServices>()>& PlatformServicesFactory()
	{
		static TFunction<std::shared_ptr<krtu::PlatformServices>()> Factory;
		return Factory;
	}

	/** Quitting waits this long for the session's end and the queues' last write (then the game goes anyway). */
	constexpr auto ShutdownWait = std::chrono::seconds(2);

	/** A fixed bug waits this long to reach the game thread; past it, it is told on the next look instead. */
	constexpr auto FixHandOffWait = std::chrono::milliseconds(5000);

	/** Whether `Turn` still lasts on `Weak`'s client (false once the client is gone). */
	bool StillPlays(const std::weak_ptr<krtu::Client>& Weak, const krtu::PlayerTurn& Turn)
	{
		const std::shared_ptr<krtu::Client> Held = Weak.lock();
		return Held && KrtuworksTurns::StillPlays(*Held, Turn);
	}

	/** The turn of the player a notice is about (the core names them inside the handler), or none when another plays already. */
	std::optional<krtu::PlayerTurn> NoticeTurn(const std::weak_ptr<krtu::Client>& Weak)
	{
		const std::shared_ptr<krtu::Client> Held = Weak.lock();
		return Held ? KrtuworksTurns::TurnOf(*Held, Held->callMoment().subject) : std::nullopt;
	}

	/** A player's answer that reaches the game thread after the player changed is not the game's to show. */
	FKrtuworksError PlayerChanged()
	{
		FKrtuworksError Error;
		Error.Code = TEXT("context_changed");
		Error.Message = TEXT("The player changed before the answer reached the game; it was dropped.");
		return Error;
	}

	/**
	 * `Work` on a thread of its own, then on the game thread `OnDone` (or `OnFailure`). `OwnerOf` (after `Work`, on its
	 * thread) gives the turn the answer belongs to; one with a player is handed over only while that turn lasts.
	 * `Caller`, when given, is the moment the game called in: the work runs only if that player's turn still lasts
	 * when it starts, and as of that moment (Client::atMoment), so a switch while it runs cannot put the first
	 * player's save or report on the next player's account.
	 */
	void RunOnThread(std::shared_ptr<krtu::Client> Held, KrtuworksTurns::CallerTurn Caller, TFunction<void(krtu::Client&)> Work, TFunction<krtu::PlayerTurn(krtu::Client&)> OwnerOf, TFunction<void()> OnDone, TFunction<void(const FKrtuworksError&)> OnFailure)
	{
		if (!Held)
		{
			FKrtuworksError Error;
			Error.Code = TEXT("not_ready");
			Error.Message = TEXT("The Krtuworks SDK did not start: see the log (krtuworks-config.json).");
			OnFailure(Error);
			return;
		}
		Async(EAsyncExecution::Thread, [Held, Caller = MoveTemp(Caller), Work = MoveTemp(Work), OwnerOf = MoveTemp(OwnerOf), OnDone = MoveTemp(OnDone), OnFailure = MoveTemp(OnFailure)]() mutable {
			bool bDone = false;
			krtu::PlayerTurn Owner;
			FKrtuworksError Error;
			try
			{
				KrtuworksTurns::RunAsCaller(*Held, Caller, [&Work](krtu::Client& C) { Work(C); });
				Owner = OwnerOf(*Held);
				bDone = true;
			}
			catch (...)
			{
				Error = KrtuworksConvert::CurrentError();
			}
			std::weak_ptr<krtu::Client> Weak = Held;
			AsyncTask(ENamedThreads::GameThread, [bDone, Owner, Weak, Error = MoveTemp(Error), OnDone = MoveTemp(OnDone), OnFailure = MoveTemp(OnFailure)]() {
				if (bDone && Owner.subject && !StillPlays(Weak, Owner))
				{
					OnFailure(PlayerChanged());
				}
				else if (bDone)
				{
					OnDone();
				}
				else
				{
					OnFailure(Error);
				}
			});
		});
	}

	std::optional<std::string> Clip(const FString& Text, int32 Max)
	{
		const FString Trimmed = Text.TrimStartAndEnd();
		if (Trimmed.IsEmpty())
		{
			return std::nullopt;
		}
		return ToStd(Trimmed.Left(Max));
	}

	krtu::DeviceInfo DeviceDescription()
	{
		krtu::DeviceInfo Device;
		Device.os = KrtuworksPlatform::OsName();
		Device.osVersion = Clip(FPlatformMisc::GetOSVersion(), 40);
		Device.model = Clip(FPlatformMisc::GetDeviceMakeAndModel(), 80);
		Device.gpu = Clip(FPlatformMisc::GetPrimaryGPUBrand(), 120);
		const uint32 RamGb = FPlatformMemory::GetPhysicalGBRam();
		if (RamGb > 0)
		{
			Device.ramMb = static_cast<int>(RamGb) * 1024;
		}
		FDisplayMetrics Metrics;
		FDisplayMetrics::RebuildDisplayMetrics(Metrics);
		if (Metrics.PrimaryDisplayWidth > 0 && Metrics.PrimaryDisplayHeight > 0)
		{
			Device.screenWidth = Metrics.PrimaryDisplayWidth;
			Device.screenHeight = Metrics.PrimaryDisplayHeight;
		}
		return Device;
	}

	std::string EnvironmentOf(const UKrtuworksSettings& Settings)
	{
		switch (Settings.Environment)
		{
		case EKrtuworksEnvironment::Test:
			return "TEST";
		case EKrtuworksEnvironment::Live:
			return "LIVE";
		default:
#if UE_BUILD_SHIPPING
			return "LIVE";
#else
			return "TEST";
#endif
		}
	}

	bool IsConsole()
	{
		const FString Name = UGameplayStatics::GetPlatformName();
		return Name == FString(TEXT("PS4")) || Name == FString(TEXT("PS5")) || Name == FString(TEXT("XboxOne")) || Name == FString(TEXT("XSX")) || Name == FString(TEXT("Switch"));
	}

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

	/** The SDK's own folder under the game's saved data, as an absolute UTF-8 path. */
	std::string SdkFolder()
	{
		const FString Relative = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("Krtuworks"));
		return ToStd(IFileManager::Get().ConvertToAbsolutePathForExternalAppForWrite(*Relative));
	}
}

void UKrtuworksSubsystem::SetPlatformServicesFactory(TFunction<std::shared_ptr<krtu::PlatformServices>()> Factory)
{
	PlatformServicesFactory() = MoveTemp(Factory);
}

void UKrtuworksSubsystem::RunErased(TFunction<void(krtu::Client&)> Work, TFunction<void()> OnDone, TFunction<void(const FKrtuworksError&)> OnFailure)
{
	// The call and its answer belong to the turn of whoever plays when the game asks (nobody's when no one plays).
	KrtuworksTurns::CallerTurn Caller = Client ? KrtuworksTurns::CallerOf(*Client) : std::nullopt;
	const krtu::PlayerTurn Owner = Caller ? Caller->second : krtu::PlayerTurn();
	RunOnThread(Client, MoveTemp(Caller), MoveTemp(Work), [Owner](krtu::Client&) { return Owner; }, MoveTemp(OnDone), MoveTemp(OnFailure));
}

void UKrtuworksSubsystem::RunNamed(TFunction<void(krtu::Client&)> Work, TFunction<std::string()> OwnerOf, TFunction<void()> OnDone, TFunction<void(const FKrtuworksError&)> OnFailure)
{
	RunOnThread(Client, std::nullopt, MoveTemp(Work), [OwnerOf = MoveTemp(OwnerOf)](krtu::Client& C) {
		const std::string Named = OwnerOf();
		if (Named.empty())
		{
			return krtu::PlayerTurn();
		}
		const std::optional<krtu::PlayerTurn> Turn = KrtuworksTurns::TurnOf(C, Named);
		if (!Turn)
		{
			throw krtu::Error("context_changed", "The player changed before the answer reached the game; it was dropped.");
		}
		return *Turn;
	}, MoveTemp(OnDone), MoveTemp(OnFailure));
}

void UKrtuworksSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	Writes = MakeUnique<UE::Tasks::FPipe>(TEXT("KrtuworksWrites"));
	const UKrtuworksSettings& Settings = *GetDefault<UKrtuworksSettings>();
	FString ConfigText;
	const bool bHasConfig = FFileHelper::LoadFileToString(ConfigText, *KrtuworksConvert::ConfigFilePath());
	if (!bHasConfig)
	{
		UE_LOG(LogKrtuworks, Error, TEXT("Krtuworks SDK: no krtuworks-config.json at %s; download it from the partner console's Credentials page."), *KrtuworksConvert::ConfigFilePath());
	}
	try
	{
		krtu::Options Options;
		if (PlatformServicesFactory())
		{
			Options.platformServices = PlatformServicesFactory()();
		}
		Options.platform = Options.platformServices ? "STEAM" : KrtuworksPlatform::PlatformName();
		Options.build = ToStd(GetDefault<UGeneralProjectSettings>()->ProjectVersion);
		// What the validator checks, even when the config is missing or does not read.
		ValidatorOptions = Options;
		if (!bHasConfig)
		{
			return;
		}
		Options.config = krtu::AppConfig::fromJson(ToStd(ConfigText));
		ValidatorOptions = Options;
		Options.environment = EnvironmentOf(Settings);
		const std::string Root = SdkFolder();
		Options.store = std::make_shared<krtu::FileStore>(std::make_shared<krtu::StdFileSystem>(Root + "/store"));
		UiStore = Options.store;
		Options.secrets = KrtuworksPlatform::MakeSecretStore(Root, Options.config.appId);
		Options.http = std::make_shared<FUnrealHttpTransport>();
		Options.device = DeviceDescription();
		Options.locale = ToStd(FInternationalization::Get().GetCurrentLanguage()->GetName());
		Options.sessions = Settings.bSessions;
		Options.positionSampleSeconds = Settings.PositionSampleSeconds;
		ValidatorOptions = Options;
		Client = std::shared_ptr<krtu::Client>(krtu::Client::initialize(MoveTemp(Options)));
	}
	catch (...)
	{
		const FKrtuworksError Error = KrtuworksConvert::CurrentError();
		UE_LOG(LogKrtuworks, Error, TEXT("Krtuworks SDK did not start: %s (%s)"), *Error.Message, *Error.Code);
		Client.reset();
		return;
	}
	UE_LOG(LogKrtuworks, Log, TEXT("Krtuworks SDK started (%s, %s)."), *ToFString(Client->appType()), *ToFString(Client->environment()));

	BuildUi();

	TWeakObjectPtr<UKrtuworksSubsystem> Self(this);
	Client->setIdentityChangedHandler([Self](const krtu::IdentityChange& Change) {
		AsyncTask(ENamedThreads::GameThread, [Self, Converted = KrtuworksConvert::ToChange(Change)]() {
			if (Self.IsValid())
			{
				Self->OnIdentityChanged.Broadcast(Converted);
			}
		});
	});
	Client->setMergeSettledHandler([Self](const krtu::MergeSettlement& Settled) {
		AsyncTask(ENamedThreads::GameThread, [Self, Previous = ToFString(Settled.previousSubject), Waiting = static_cast<int32>(Settled.waitingSaves.size())]() {
			if (Self.IsValid())
			{
				Self->OnMergeSettled.Broadcast(Previous, Waiting);
			}
		});
	});
	const std::shared_ptr<FKrtuworksUiSlot> Slot = UiSlot;
	const std::weak_ptr<krtu::Client> Weak = Client;
	Client->setLinkReminderHandler([Self, Slot, Weak](const std::string& Reason) {
		const std::optional<krtu::PlayerTurn> Turn = NoticeTurn(Weak);
		if (!Turn)
		{
			return;
		}
		AsyncTask(ENamedThreads::GameThread, [Self, Weak, Owner = *Turn, Converted = ToFString(Reason)]() {
			if (Self.IsValid() && StillPlays(Weak, Owner))
			{
				Self->OnLinkReminder.Broadcast(Converted);
			}
		});
		// The ready-made corner prompt waits for the player's answer: not on the SDK's thread.
		Async(EAsyncExecution::Thread, [Slot]() {
			if (const std::shared_ptr<krtu::UiController> Ui = Slot->Get())
			{
				Ui->remind();
			}
		});
	});
	// A fix counts as told only once OnBugFixed has it, on the game thread, with its player still playing.
	Client->setBugFixedReceiver([Self, Weak](const krtu::BugReportView& Report) {
		const std::optional<krtu::PlayerTurn> Turn = NoticeTurn(Weak);
		if (!Turn)
		{
			return false;
		}
		const FKrtuworksBugReport Converted = KrtuworksConvert::ToBugReport(Report);
		const auto Tell = [Self, Weak, Owner = *Turn, Converted]() {
			const bool bTold = Self.IsValid() && Self->OnBugFixed.IsBound() && StillPlays(Weak, Owner);
			if (bTold)
			{
				Self->OnBugFixed.Broadcast(Converted);
			}
			return bTold;
		};
		if (IsInGameThread())
		{
			return Tell();
		}
		return KrtuworksHandOff::Wait([](std::function<void()> Run) { AsyncTask(ENamedThreads::GameThread, [Run = MoveTemp(Run)]() { Run(); }); }, Tell, FixHandOffWait);
	});
	// Same hand-off as a fixed bug: told once it has reached the game thread with its player still playing.
	Client->setCrashFixedReceiver([Self, Weak](const krtu::CrashIssueView& Issue) {
		const std::optional<krtu::PlayerTurn> Turn = NoticeTurn(Weak);
		if (!Turn)
		{
			return false;
		}
		const FKrtuworksCrashIssue Converted = KrtuworksConvert::ToCrashIssue(Issue);
		const auto Tell = [Self, Weak, Owner = *Turn, Converted]() {
			const bool bTold = Self.IsValid() && Self->OnCrashFixed.IsBound() && StillPlays(Weak, Owner);
			if (bTold)
			{
				Self->OnCrashFixed.Broadcast(Converted);
			}
			return bTold;
		};
		if (IsInGameThread())
		{
			return Tell();
		}
		return KrtuworksHandOff::Wait([](std::function<void()> Run) { AsyncTask(ENamedThreads::GameThread, [Run = MoveTemp(Run)]() { Run(); }); }, Tell, FixHandOffWait);
	});
	Client->setPlatformLinkNoticeHandler([Self, Weak](const krtu::PlatformLink& Link) {
		const std::optional<krtu::PlayerTurn> Turn = NoticeTurn(Weak);
		if (!Turn)
		{
			return;
		}
		AsyncTask(ENamedThreads::GameThread, [Self, Weak, Owner = *Turn, AccountId = ToFString(Link.platformAccountId), State = ToFString(Link.state)]() {
			if (Self.IsValid() && StillPlays(Weak, Owner))
			{
				Self->OnPlatformLinkNotice.Broadcast(AccountId, State);
			}
		});
	});
	Client->setPlatformSaveConflictHandler([Self, Slot, Weak](const krtu::PlatformSaveConflict& Conflict) {
		const std::optional<krtu::PlayerTurn> Turn = NoticeTurn(Weak);
		if (!Turn)
		{
			return;
		}
		AsyncTask(ENamedThreads::GameThread, [Self, Weak, Owner = *Turn, Converted = KrtuworksConvert::ToPlatformSaveConflict(Conflict)]() {
			if (Self.IsValid() && StillPlays(Weak, Owner))
			{
				Self->OnPlatformSaveConflict.Broadcast(Converted);
			}
		});
		Async(EAsyncExecution::Thread, [Slot, Conflict]() {
			if (const std::shared_ptr<krtu::UiController> Ui = Slot->Get())
			{
				// Nobody waits on this thread: an error escaping it would end the game.
				try
				{
					Ui->resolvePlatformSaveConflict(Conflict);
				}
				catch (const std::exception& Err)
				{
					UE_LOG(LogKrtuworks, Warning, TEXT("Krtuworks SDK: the Steam Cloud save choice did not go through: %s"), UTF8_TO_TCHAR(Err.what()));
				}
			}
		});
	});
	if (Settings.bCaptureCrashes)
	{
		CrashWatch = std::make_shared<FKrtuworksCrashWatch>();
		FKrtuworksCrashWatch::FOptions WatchOptions;
		WatchOptions.Client = Client;
		WatchOptions.Platform = ToFString(ValidatorOptions ? ValidatorOptions->platform : std::string());
		WatchOptions.Build = GetDefault<UGeneralProjectSettings>()->ProjectVersion;
		// Ensures and hangs are found off the game thread: they go to the core through the same run helper as the nodes' work.
		WatchOptions.Report = [this](krtu::CrashInput Input) {
			RunErased([Input = MoveTemp(Input)](krtu::Client& C) { C.reportCrash(Input); }, []() {},
				[](const FKrtuworksError& Error) { UE_LOG(LogKrtuworks, Warning, TEXT("Krtuworks: a crash report was not kept: %s (%s)"), *Error.Message, *Error.Code); });
		};
		CrashWatch->Start(MoveTemp(WatchOptions));
		// Before another player takes over, the crash reporter forgets the earlier one: the change waits until the
		// game thread has cleared it, however long a busy game thread takes (no lock it needs is held meanwhile).
		Client->setPlayerChangingHandler([Watch = std::weak_ptr<FKrtuworksCrashWatch>(CrashWatch)](const krtu::PlayerTurn& Leaving) {
			if (const std::shared_ptr<FKrtuworksCrashWatch> Held = Watch.lock())
			{
				Held->ForgetPlayer(Leaving);
			}
		});
	}
	BackgroundHandle = FCoreDelegates::ApplicationWillEnterBackgroundDelegate.AddUObject(this, &UKrtuworksSubsystem::OnEnterBackground);
	ForegroundHandle = FCoreDelegates::ApplicationHasEnteredForegroundDelegate.AddUObject(this, &UKrtuworksSubsystem::OnEnterForeground);

	// The system closed the app while the sign-in page was open; the page's return address started it again.
	if (const std::optional<std::string> Launch = KrtuworksPlatform::LaunchAddress())
	{
		if (Launch->rfind(Client->appScheme() + ":", 0) == 0)
		{
			const std::string Address = *Launch;
			RunFor<krtu::Player>(
				[](const krtu::Player& Player) { return Player.subject; },
				[Address](krtu::Client& C) { return C.completeSignIn(Address); },
				[](const krtu::Player&) {},
				[](const FKrtuworksError& Error) { UE_LOG(LogKrtuworks, Log, TEXT("Krtuworks: the sign-in that started the app did not finish (%s)."), *Error.Code); });
		}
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

void UKrtuworksSubsystem::Validate(TFunction<void(const FKrtuworksValidationReport&)> OnDone)
{
	const krtu::Options Options = ValidatorOptions.value_or(krtu::Options());
	// The round waits on the network: a thread of its own, then the report on the game thread.
	Async(EAsyncExecution::Thread, [Options, OnDone = MoveTemp(OnDone)]() mutable {
		FKrtuworksValidationReport Report = KrtuworksConvert::ToValidationReport(krtu::validate(Options));
		AsyncTask(ENamedThreads::GameThread, [Report = MoveTemp(Report), OnDone = MoveTemp(OnDone)]() {
			for (const FKrtuworksValidationCheck& Check : Report.Checks)
			{
				const FString Why = Check.Detail.IsEmpty() ? FString() : FString::Printf(TEXT(": %s"), *Check.Detail);
				const FString Line = FString::Printf(TEXT("Krtuworks validator %s: %s %s (%s)%s"), *Report.Build, *Check.Status, *Check.Key, *Check.Title, *Why);
				if (Check.Status == TEXT("FAILED"))
				{
					UE_LOG(LogKrtuworks, Error, TEXT("%s"), *Line);
				}
				else if (Check.Status == TEXT("SKIPPED"))
				{
					UE_LOG(LogKrtuworks, Warning, TEXT("%s"), *Line);
				}
				else
				{
					UE_LOG(LogKrtuworks, Log, TEXT("%s"), *Line);
				}
			}
			UE_LOG(LogKrtuworks, Log, TEXT("Krtuworks validator: %s %s."), *Report.Build, Report.bOk ? TEXT("passed") : TEXT("has failed checks"));
			OnDone(Report);
		});
	});
}

void UKrtuworksSubsystem::Deinitialize()
{
	if (CrashWatch)
	{
		if (Client)
		{
			Client->setPlayerChangingHandler(nullptr);
		}
		CrashWatch->Stop();
		CrashWatch.reset();
	}
	FCoreDelegates::ApplicationWillEnterBackgroundDelegate.Remove(BackgroundHandle);
	FCoreDelegates::ApplicationHasEnteredForegroundDelegate.Remove(ForegroundHandle);
	if (Writes)
	{
		Writes->WaitUntilEmpty();
	}
	if (UiHost)
	{
		// Anyone waiting on a screen is let go before the client shuts down.
		UiHost->Shutdown();
	}
	if (UiSlot)
	{
		UiSlot->Set(nullptr);
	}
	if (const std::shared_ptr<krtu::Client> Held = MoveTemp(Client))
	{
		Held->setIdentityChangedHandler(nullptr);
		Held->setMergeSettledHandler(nullptr);
		Held->setLinkReminderHandler(nullptr);
		Held->setBugFixedHandler(nullptr);
		Held->setCrashFixedHandler(nullptr);
		Held->setPlatformLinkNoticeHandler(nullptr);
		Held->setPlatformSaveConflictHandler(nullptr);
		// The shutdown ends the session over the network: it goes on its own thread, which keeps the client
		// alive until it is done, and quitting waits for it at most a moment.
		const std::shared_ptr<std::promise<void>> Done = std::make_shared<std::promise<void>>();
		std::future<void> Finished = Done->get_future();
		std::thread([Held, Done]() {
			try
			{
				Held->shutdown();
			}
			catch (...)
			{
				// Quitting anyway: what waits stays in the store for the next launch.
			}
			Done->set_value();
		}).detach();
		Finished.wait_for(ShutdownWait);
	}
	Super::Deinitialize();
}

bool UKrtuworksSubsystem::IsReady() const
{
	return Client != nullptr;
}

FKrtuworksPlayer UKrtuworksSubsystem::GetPlayer() const
{
	return Client ? KrtuworksConvert::ToPlayer(Client->player()) : FKrtuworksPlayer();
}

FString UKrtuworksSubsystem::GetEnvironment() const
{
	return Client ? ToFString(Client->environment()) : FString();
}

FString UKrtuworksSubsystem::GetAppType() const
{
	return Client ? ToFString(Client->appType()) : FString();
}

bool UKrtuworksSubsystem::Track(const FString& Type, const FKrtuworksEventData& Data)
{
	if (!Client)
	{
		return false;
	}
	try
	{
		return Client->track(ToStd(Type), KrtuworksConvert::ToJson(Data));
	}
	catch (...)
	{
		UE_LOG(LogKrtuworks, Warning, TEXT("Krtuworks: event \"%s\" not kept: %s"), *Type, *KrtuworksConvert::CurrentError().Message);
		return false;
	}
}

bool UKrtuworksSubsystem::TrackAt(const FString& Type, const FKrtuworksEventData& Data, const FKrtuworksPosition& Position)
{
	if (!Client)
	{
		return false;
	}
	try
	{
		return Client->track(ToStd(Type), KrtuworksConvert::ToJson(Data), KrtuworksConvert::ToPosition(Position));
	}
	catch (...)
	{
		UE_LOG(LogKrtuworks, Warning, TEXT("Krtuworks: event \"%s\" not kept: %s"), *Type, *KrtuworksConvert::CurrentError().Message);
		return false;
	}
}

void UKrtuworksSubsystem::EnqueueWrite(TFunction<void(krtu::Client&)> Write)
{
	if (!Client || !Writes)
	{
		return;
	}
	// Who plays and the time are taken now: the pipe runs the write later, and a write made before a player switch stays with the first player.
	EnqueueWriteAt(Client->callMoment(), MoveTemp(Write));
}

void UKrtuworksSubsystem::EnqueueWriteAt(const krtu::CallMoment& Moment, TFunction<void(krtu::Client&)> Write)
{
	std::shared_ptr<krtu::Client> Held = Client;
	if (!Held || !Writes)
	{
		return;
	}
	Writes->Launch(TEXT("KrtuworksWrite"), [Held, Moment, Write = MoveTemp(Write)]() {
		try
		{
			Held->atMoment(Moment, [&Held, &Write]() { Write(*Held); });
		}
		catch (...)
		{
			const FKrtuworksError Error = KrtuworksConvert::CurrentError();
			UE_LOG(LogKrtuworks, Warning, TEXT("Krtuworks: %s (%s)"), *Error.Message, *Error.Code);
		}
	});
}

void UKrtuworksSubsystem::LevelStart(const FKrtuworksLevel& Level)
{
	EnqueueWrite([Ref = KrtuworksConvert::ToLevel(Level)](krtu::Client& C) { C.levelStart(Ref); });
}

void UKrtuworksSubsystem::LevelComplete(bool bHasScore, double Score)
{
	EnqueueWrite([bHasScore, Score](krtu::Client& C) { C.levelComplete(bHasScore ? std::optional<double>(Score) : std::nullopt); });
}

void UKrtuworksSubsystem::LevelFail(bool bHasScore, double Score)
{
	EnqueueWrite([bHasScore, Score](krtu::Client& C) { C.levelFail(bHasScore ? std::optional<double>(Score) : std::nullopt); });
}

void UKrtuworksSubsystem::LevelQuit()
{
	EnqueueWrite([](krtu::Client& C) { C.levelQuit(); });
}

void UKrtuworksSubsystem::LevelCheckpoint(const FString& Name)
{
	EnqueueWrite([Checkpoint = ToStd(Name)](krtu::Client& C) { C.levelCheckpoint(Checkpoint); });
}

void UKrtuworksSubsystem::LevelRestart()
{
	EnqueueWrite([](krtu::Client& C) { C.levelRestart(); });
}

void UKrtuworksSubsystem::Death(const FString& Cause, const FString& Enemy, bool bHasPosition, const FKrtuworksPosition& Position)
{
	std::optional<std::string> EnemyName;
	if (!Enemy.IsEmpty())
	{
		EnemyName = ToStd(Enemy);
	}
	std::optional<krtu::EventPosition> Place;
	if (bHasPosition)
	{
		Place = KrtuworksConvert::ToPosition(Position);
	}
	EnqueueWrite([CauseName = ToStd(Cause), EnemyName, Place](krtu::Client& C) { C.death(CauseName, EnemyName, Place); });
}

void UKrtuworksSubsystem::SamplePosition(const FKrtuworksPosition& Position)
{
	// Called every frame: the core's active clock moves in whole seconds, so one look a second is all it can use.
	const double Now = FPlatformTime::Seconds();
	if (Now < NextPositionLook)
	{
		return;
	}
	NextPositionLook = Now + 1.0;
	EnqueueWrite([Place = KrtuworksConvert::ToPosition(Position)](krtu::Client& C) { C.samplePosition(Place); });
}

void UKrtuworksSubsystem::ReportError(const FString& Message, const FString& Kind, const FString& Fingerprint, bool bHandled)
{
	std::optional<std::string> Print;
	if (!Fingerprint.IsEmpty())
	{
		Print = ToStd(Fingerprint);
	}
	EnqueueWrite([Text = ToStd(Message), KindName = ToStd(Kind), Print, bHandled](krtu::Client& C) { C.error(Text, KindName, Print, bHandled); });
}

void UKrtuworksSubsystem::Log(const FString& Message)
{
	EnqueueWrite([Text = ToStd(Message)](krtu::Client& C) { C.log(Text); });
}

void UKrtuworksSubsystem::ReportCrash(const FString& Type, const FString& Message, bool bHandled)
{
	if (!Client)
	{
		return;
	}
	krtu::CrashInput Input;
	Input.type = ToStd(Type);
	Input.message = ToStd(Message);
	Input.handled = bHandled;
	// The report belongs to whoever plays now, whatever happens while the picture is taken: their session,
	// statistics choice and level as of now.
	Input.context = Client->crashContext();
	const krtu::CallMoment Moment = Input.context->moment;
	const krtu::PlayerTurn Turn = Client->playerTurn();
	if (!Client->crashSetup().media)
	{
		EnqueueWriteAt(Moment, [Input](krtu::Client& C) { C.reportCrash(Input); });
		return;
	}
	TWeakObjectPtr<UKrtuworksSubsystem> Self(this);
	KrtuworksScreenshot::CaptureScaled(80, 1920, [Self, Moment, Turn, Input](TArray<uint8> Bytes) mutable {
		if (!Self.IsValid())
		{
			return;
		}
		// The engine draws the picture at the end of a later frame: when anyone else played in between, it
		// may show them; the report stays the caller's, without it.
		if (Bytes.Num() > 0 && Self->Client && KrtuworksTurns::StillPlays(*Self->Client, Turn))
		{
			Input.screenshot = KrtuworksConvert::ToBytes(Bytes);
		}
		Self->EnqueueWriteAt(Moment, [Input](krtu::Client& C) { C.reportCrash(Input); });
	});
}

FKrtuworksCrashedLastTime UKrtuworksSubsystem::GetCrashedLastTime() const
{
	return Client ? KrtuworksConvert::ToCrashedLastTime(Client->crashedLastTime()) : FKrtuworksCrashedLastTime();
}

void UKrtuworksSubsystem::IncrementStat(const FString& Key, double By)
{
	EnqueueWrite([StatKey = ToStd(Key), By](krtu::Client& C) { C.incrementStat(StatKey, By); });
}

void UKrtuworksSubsystem::SetStat(const FString& Key, double Value)
{
	EnqueueWrite([StatKey = ToStd(Key), Value](krtu::Client& C) { C.setStat(StatKey, Value); });
}

void UKrtuworksSubsystem::UnlockAchievement(const FString& Key)
{
	EnqueueWrite([AchievementKey = ToStd(Key)](krtu::Client& C) { C.unlockAchievement(AchievementKey); });
}

void UKrtuworksSubsystem::SubmitScore(const FString& Key, int64 Value, const TArray<uint8>& Details)
{
	std::optional<std::string> Bytes;
	if (Details.Num() > 0)
	{
		Bytes = KrtuworksConvert::ToBytes(Details);
	}
	EnqueueWrite([BoardKey = ToStd(Key), Value, Bytes](krtu::Client& C) { C.submitScore(BoardKey, Value, Bytes); });
}

void UKrtuworksSubsystem::ClearPresence()
{
	EnqueueWrite([](krtu::Client& C) { C.clearPresence(); });
}

void UKrtuworksSubsystem::SetPresenceGroup(const FString& GroupId, int32 Size)
{
	std::optional<std::string> Group;
	std::optional<int> Count;
	if (!GroupId.IsEmpty())
	{
		Group = ToStd(GroupId);
		if (Size > 0)
		{
			Count = static_cast<int>(Size);
		}
	}
	EnqueueWrite([Group, Count](krtu::Client& C) { C.setPresenceGroup(Group, Count); });
}

FKrtuworksGate UKrtuworksSubsystem::GetGate() const
{
	return Client ? KrtuworksConvert::ToGate(Client->getGate()) : FKrtuworksGate();
}

TMap<FString, bool> UKrtuworksSubsystem::GetModuleStates() const
{
	TMap<FString, bool> States;
	if (Client)
	{
		for (const auto& Entry : Client->moduleStates())
		{
			States.Add(ToFString(Entry.first), Entry.second);
		}
	}
	return States;
}

FString UKrtuworksSubsystem::GetConfigString(const FString& Key, const FString& Fallback) const
{
	return Client ? ToFString(Client->value<std::string>(ToStd(Key), ToStd(Fallback))) : Fallback;
}

double UKrtuworksSubsystem::GetConfigNumber(const FString& Key, double Fallback) const
{
	return Client ? Client->value<double>(ToStd(Key), Fallback) : Fallback;
}

bool UKrtuworksSubsystem::GetConfigBool(const FString& Key, bool Fallback) const
{
	return Client ? Client->value<bool>(ToStd(Key), Fallback) : Fallback;
}

FString UKrtuworksSubsystem::GetConfigJson(const FString& Key) const
{
	return Client ? ToFString(Client->value(ToStd(Key)).dump()) : FString(TEXT("null"));
}

void UKrtuworksSubsystem::OnEnterBackground()
{
	if (Client)
	{
		Client->setForeground(false);
	}
	if (CrashWatch)
	{
		CrashWatch->SetForeground(false);
	}
}

void UKrtuworksSubsystem::OnEnterForeground()
{
	if (Client)
	{
		Client->setForeground(true);
	}
	if (CrashWatch)
	{
		CrashWatch->SetForeground(true);
	}
	KrtuworksPlatform::Resumed();
}
