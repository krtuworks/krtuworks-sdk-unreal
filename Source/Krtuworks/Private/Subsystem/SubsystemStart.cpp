#include "KrtuworksSubsystem.h"

#include "GeneralProjectSettings.h"
#include "HAL/FileManager.h"
#include "Internationalization/Culture.h"
#include "Internationalization/Internationalization.h"
#include "KrtuworksConvert.h"
#include "KrtuworksCore/Store.h"
#include "KrtuworksPlatform.h"
#include "KrtuworksSettings.h"
#include "Misc/CoreDelegates.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Subsystem/SubsystemCrashes.h"
#include "Subsystem/SubsystemDevice.h"
#include "Subsystem/SubsystemNotices.h"
#include "Subsystem/SubsystemStart.h"
#include "Ui/KrtuworksUiLook.h"
#include "UnrealHttpTransport.h"

using KrtuworksConvert::ToFString;
using KrtuworksConvert::ToStd;
using KrtuworksSubsystemParts::DeviceDescription;

namespace
{
	TFunction<std::shared_ptr<krtu::PlatformServices>()>& PlatformServicesFactory()
	{
		static TFunction<std::shared_ptr<krtu::PlatformServices>()> Factory;
		return Factory;
	}

	TFunction<FKrtuworksMobileBridges()>& MobileBridgesFactory()
	{
		static TFunction<FKrtuworksMobileBridges()> Factory;
		return Factory;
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

void UKrtuworksSubsystem::SetMobileBridgesFactory(TFunction<FKrtuworksMobileBridges()> Factory)
{
	MobileBridgesFactory() = MoveTemp(Factory);
}

void UKrtuworksSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	Writes = MakeUnique<UE::Tasks::FPipe>(TEXT("KrtuworksWrites"));
	KrtuworksSubsystemParts::FStarted Started;
	KrtuworksSubsystemParts::StartClient(Started);
	ValidatorOptions = Started.ValidatorOptions;
	UiStore = Started.UiStore;
	Client = Started.Client;
	if (!Client)
	{
		return;
	}
	UE_LOG(LogKrtuworks, Log, TEXT("Krtuworks SDK started (%s, %s)."), *ToFString(Client->appType()), *ToFString(Client->environment()));

	BuildUi();

	KrtuworksSubsystemParts::InstallNotices(*this, Client, UiSlot);
	if (GetDefault<UKrtuworksSettings>()->bCaptureCrashes)
	{
		CrashWatch = KrtuworksSubsystemParts::StartCrashWatch(*this, Client, ValidatorOptions ? ValidatorOptions->platform : std::string());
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

namespace KrtuworksSubsystemParts
{
	void StartClient(FStarted& Started)
	{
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
			Options.platform = Options.platformServices ? Options.platformServices->platformName() : KrtuworksPlatform::PlatformName();
			if (MobileBridgesFactory())
			{
				const FKrtuworksMobileBridges Bridges = MobileBridgesFactory()();
				Options.storeBridge = Bridges.Store;
				Options.adsBridges = Bridges.Ads;
				Options.identityBridge = Bridges.Identity;
				Options.deviceProofBridge = Bridges.DeviceProof;
			}
			Options.build = ToStd(GetDefault<UGeneralProjectSettings>()->ProjectVersion);
			// What the validator checks, even when the config is missing or does not read.
			Started.ValidatorOptions = Options;
			if (!bHasConfig)
			{
				return;
			}
			Options.config = krtu::AppConfig::fromJson(ToStd(ConfigText));
			Started.ValidatorOptions = Options;
			Options.environment = EnvironmentOf(Settings);
			const std::string Root = SdkFolder();
			Options.secrets = KrtuworksPlatform::MakeSecretStore(Root, Options.config.appId);
			// The store is shared by the same copies of the game as the secrets are: the sections that change a stored record are held across them.
			Options.store = std::make_shared<krtu::FileStore>(std::make_shared<krtu::StdFileSystem>(Root + "/store"), Options.secrets->processScope());
			Started.UiStore = Options.store;
			Options.http = std::make_shared<FUnrealHttpTransport>();
			Options.device = DeviceDescription();
			Options.locale = ToStd(FInternationalization::Get().GetCurrentLanguage()->GetName());
			Options.sessions = Settings.bSessions;
			Options.autoPlatformSignIn = Settings.bAutoPlatformSignIn;
			Options.positionSampleSeconds = Settings.PositionSampleSeconds;
			Started.ValidatorOptions = Options;
			Started.Client = std::shared_ptr<krtu::Client>(krtu::Client::initialize(MoveTemp(Options)));
		}
		catch (...)
		{
			const FKrtuworksError Error = KrtuworksConvert::CurrentError();
			UE_LOG(LogKrtuworks, Error, TEXT("Krtuworks SDK did not start: %s (%s)"), *Error.Message, *Error.Code);
			Started.Client.reset();
			return;
		}
	}
}
