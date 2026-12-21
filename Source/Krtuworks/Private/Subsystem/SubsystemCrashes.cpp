#include "KrtuworksSubsystem.h"

#include "GeneralProjectSettings.h"
#include "KrtuworksConvert.h"
#include "KrtuworksCrashWatch.h"
#include "KrtuworksScreenshot.h"
#include "KrtuworksTurns.h"
#include "Subsystem/SubsystemCrashes.h"

using KrtuworksConvert::ToFString;
using KrtuworksConvert::ToStd;

namespace KrtuworksSubsystemParts
{
	std::shared_ptr<FKrtuworksCrashWatch> StartCrashWatch(UKrtuworksSubsystem& Subsystem, const std::shared_ptr<krtu::Client>& Client, const std::string& Platform)
	{
		const std::shared_ptr<FKrtuworksCrashWatch> CrashWatch = std::make_shared<FKrtuworksCrashWatch>();
		FKrtuworksCrashWatch::FOptions WatchOptions;
		WatchOptions.Client = Client;
		WatchOptions.Platform = ToFString(Platform);
		WatchOptions.Build = GetDefault<UGeneralProjectSettings>()->ProjectVersion;
		// Ensures and hangs are found off the game thread: they go to the core through the same run helper as the nodes' work.
		WatchOptions.Report = [&Subsystem](krtu::CrashInput Input) {
			Subsystem.RunErased([Input = MoveTemp(Input)](krtu::Client& C) { C.reportCrash(Input); }, []() {},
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
		return CrashWatch;
	}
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
