#include "KrtuworksCrashWatch.h"

#include "Async/Async.h"
#include "Containers/Ticker.h"
#include "GenericPlatform/GenericPlatformCrashContext.h"
#include "HAL/PlatformTime.h"
#include "KrtuworksConvert.h"
#include "KrtuworksCrashEnsure.h"
#include "KrtuworksCrashGameData.h"
#include "KrtuworksCrashHangs.h"
#include "KrtuworksCrashLog.h"
#include "KrtuworksCrashPoll.h"
#include "KrtuworksCrashSink.h"
#include "Misc/App.h"
#include "Misc/CoreDelegates.h"

using KrtuworksConvert::ToStd;

namespace
{
	constexpr double PollSeconds = 1.0;
}

/** The parts of the crash watch, each owning its own state; this holds them and the engine hooks that drive them. */
struct FKrtuworksCrashWatch::FImpl
{
	explicit FImpl(const std::string& ProjectName) : Ensure(ProjectName), Poll(std::make_shared<FKrtuworksCrashPoll>(*Sink, GameData, Log)) {}

	const std::shared_ptr<FKrtuworksCrashSink> Sink = std::make_shared<FKrtuworksCrashSink>();
	FKrtuworksCrashGameData GameData;
	FKrtuworksCrashLog Log{*Sink};
	FKrtuworksCrashEnsure Ensure;
	const std::shared_ptr<FKrtuworksCrashPoll> Poll;
	FKrtuworksCrashHangs Hangs{*Sink};

	FDelegateHandle EnsureHandle;
	FDelegateHandle TrimHandle;
	FDelegateHandle OutOfMemoryHandle;
	FTSTicker::FDelegateHandle Ticker;
	// Game thread only.
	double NextPoll = 0.0;

	void RegisterEngineHooks(const std::weak_ptr<FImpl>& Weak);
	/** Once a frame on the game thread: the stamp the hang watch reads, the player's crash data, and once a second the poll. */
	bool Tick();
};

void FKrtuworksCrashWatch::FImpl::RegisterEngineHooks(const std::weak_ptr<FImpl>& Weak)
{
	EnsureHandle = FCoreDelegates::OnHandleSystemEnsure.AddLambda([Weak]() {
		if (const std::shared_ptr<FImpl> Held = Weak.lock())
		{
			Held->Ensure.OnEnsure(Held->Sink, Held->Log);
		}
	});
	// Only flags: these run where memory is short, so nothing is allocated or written here; the next poll tells the core.
	TrimHandle = FCoreDelegates::GetMemoryTrimDelegate().AddLambda([Weak]() {
		if (const std::shared_ptr<FImpl> Held = Weak.lock())
		{
			Held->Poll->NoteLowMemory();
		}
	});
	OutOfMemoryHandle = FCoreDelegates::GetOutOfMemoryDelegate().AddLambda([Weak]() {
		if (const std::shared_ptr<FImpl> Held = Weak.lock())
		{
			Held->Poll->NoteLowMemory();
		}
	});
	Ticker = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([Weak](float) {
		const std::shared_ptr<FImpl> Held = Weak.lock();
		return Held && Held->Tick();
	}));
}

bool FKrtuworksCrashWatch::FImpl::Tick()
{
	if (Sink->bStopping.load())
	{
		return false;
	}
	const double Now = FPlatformTime::Seconds();
	Hangs.Stamp(Now);
	if (const std::shared_ptr<krtu::Client> Alive = Sink->Client.lock())
	{
		GameData.RefreshIfAnotherPlays(Alive);
		if (Now >= NextPoll)
		{
			NextPoll = Now + PollSeconds;
			Poll->Poll(Alive);
		}
	}
	return true;
}

FKrtuworksCrashWatch::FKrtuworksCrashWatch() = default;

FKrtuworksCrashWatch::~FKrtuworksCrashWatch()
{
	Stop();
}

void FKrtuworksCrashWatch::Start(FOptions Options)
{
	if (Impl || !Options.Client)
	{
		return;
	}
	const std::shared_ptr<FImpl> Self = std::make_shared<FImpl>(ToStd(FString(FApp::GetProjectName())));
	const std::weak_ptr<FImpl> Weak = Self;
	Self->Sink->Client = Options.Client;
	Self->Sink->Report = std::move(Options.Report);
	Self->Hangs.Stamp(FPlatformTime::Seconds());
	Impl = Self;
	Gate->Open([Weak](const krtu::PlayerTurn& Leaving) {
		if (const std::shared_ptr<FImpl> Held = Weak.lock())
		{
			Held->GameData.ClearForChange(Leaving);
		}
	});

	FGenericCrashContext::SetGameData(TEXT("KrtuworksBuild"), Options.Build);
	FGenericCrashContext::SetGameData(TEXT("KrtuworksPlatform"), Options.Platform);
	Self->GameData.RefreshIfAnotherPlays(Options.Client);

	Self->Log.Attach([Weak](const std::string& Line) {
		if (const std::shared_ptr<FImpl> Held = Weak.lock())
		{
			Held->Log.NoteLine(Line, true);
		}
	});

	Self->RegisterEngineHooks(Weak);
	Self->Hangs.Start();
}

void FKrtuworksCrashWatch::Stop()
{
	const std::shared_ptr<FImpl> Self = std::move(Impl);
	Impl.reset();
	if (!Self)
	{
		return;
	}
	// A change still waiting for the game thread is cleared for here and let go.
	Gate->Close();
	Self->Sink->bStopping.store(true);
	FCoreDelegates::OnHandleSystemEnsure.Remove(Self->EnsureHandle);
	FCoreDelegates::GetMemoryTrimDelegate().Remove(Self->TrimHandle);
	FCoreDelegates::GetOutOfMemoryDelegate().Remove(Self->OutOfMemoryHandle);
	FTSTicker::GetCoreTicker().RemoveTicker(Self->Ticker);
	Self->Log.Detach();
	Self->Hangs.Stop();
}

void FKrtuworksCrashWatch::ForgetPlayer(const krtu::PlayerTurn& Leaving)
{
	Gate->BeforeChange(Leaving, IsInGameThread(), [](std::function<void()> Run) {
		AsyncTask(ENamedThreads::GameThread, [Run = MoveTemp(Run)]() { Run(); });
	});
}

void FKrtuworksCrashWatch::SetForeground(bool bForeground)
{
	if (!Impl)
	{
		return;
	}
	// A stop while the app was in the background is no hang: the clock starts again when it is back in front.
	if (bForeground)
	{
		Impl->Hangs.Stamp(FPlatformTime::Seconds());
	}
	Impl->Sink->bForeground.store(bForeground);
}
