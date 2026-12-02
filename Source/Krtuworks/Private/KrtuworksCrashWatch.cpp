#include "KrtuworksCrashWatch.h"

#include "Async/Async.h"
#include "Containers/Ticker.h"
#include "CoreGlobals.h"
#include "GenericPlatform/GenericPlatformCrashContext.h"
#include "GenericPlatform/GenericPlatformStackWalk.h"
#include "HAL/PlatformMemory.h"
#include "HAL/PlatformMisc.h"
#include "HAL/PlatformStackWalk.h"
#include "HAL/PlatformTime.h"
#include "KrtuworksConvert.h"
#include "KrtuworksScreenshot.h"
#include "KrtuworksTurns.h"
#include "Misc/App.h"
#include "Misc/CoreDelegates.h"
#include "Misc/OutputDevice.h"
#include "Misc/OutputDeviceRedirector.h"

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

using KrtuworksConvert::ToFString;
using KrtuworksConvert::ToStd;

namespace
{
	/** Longest stack kept for an ensure. */
	constexpr uint32 MaxStackDepth = 48;
	/** Error lines waiting for the core's log are cut here: a burst of errors costs the oldest. */
	constexpr std::size_t MaxPendingLines = 200;
	constexpr double PollSeconds = 1.0;
	constexpr double MemorySeconds = 5.0;
	constexpr double HangRepeatSeconds = 60.0;
	constexpr int32 FrameEdge = 640;
	constexpr int32 FrameQuality = 60;

	/** `0x1a2b`. */
	std::string HexOffset(uint64 Offset)
	{
		char Text[24];
		std::snprintf(Text, sizeof Text, "0x%llx", static_cast<unsigned long long>(Offset));
		return Text;
	}

	/** The last part of a module's path. */
	std::string BaseName(const std::string& Path)
	{
		const std::size_t Cut = Path.find_last_of("/\\");
		return Cut == std::string::npos ? Path : Path.substr(Cut + 1);
	}
}

struct FKrtuworksCrashWatch::FImpl
{
	std::weak_ptr<krtu::Client> Client;
	std::weak_ptr<FImpl> SelfRef;
	std::string ProjectName;
	TFunction<void(krtu::CrashInput)> Report;

	std::atomic<bool> bForeground{true};
	std::atomic<bool> bStopping{false};
	std::atomic<bool> bLowMemory{false};
	std::atomic<bool> bCapturing{false};
	std::atomic<double> LastStamp{0.0};

	/** An error line with the moment it was written: it goes to that player's log, whoever plays when it is handed over. */
	struct FLine
	{
		krtu::CallMoment Moment;
		std::string Text;
	};

	std::mutex LineMutex;
	std::vector<FLine> Lines;
	std::string LastError;

	FDelegateHandle EnsureHandle;
	FDelegateHandle TrimHandle;
	FDelegateHandle OutOfMemoryHandle;
	FTSTicker::FDelegateHandle Ticker;
	TUniquePtr<FOutputDevice> Device;
	std::thread HangThread;
	std::mutex WakeMutex;
	std::condition_variable Wake;

	// Game thread only.
	double NextPoll = 0.0;
	double NextFrame = 0.0;
	double NextMemory = 0.0;
	FString SentSession;
	bool bSentStatistics = false;
	bool bSentOnce = false;
	krtu::PlayerTurn SentTurn;
	/** Cleared for a change of player that has not happened yet: the earlier player's fields are not written back meanwhile. */
	bool bHolding = false;
	krtu::PlayerTurn HeldTurn;

	void NoteLine(const std::string& Line, bool bError)
	{
		// Any thread: the moment is read from the core's own short lock, which is never held across the engine.
		krtu::CallMoment Moment;
		if (const std::shared_ptr<krtu::Client> Held = Client.lock())
		{
			Moment = Held->callMoment();
		}
		std::lock_guard<std::mutex> Lock(LineMutex);
		if (bError)
		{
			LastError = Line;
		}
		if (Lines.size() >= MaxPendingLines)
		{
			Lines.erase(Lines.begin());
		}
		Lines.push_back(FLine{std::move(Moment), Line});
	}

	/**
	 * The engine's crash reporter is told which session and statistics choice a crash belongs to (game thread). The
	 * player's turn is looked at every frame: once another player plays, the fields change in that frame, not at
	 * the next poll, so a hard crash after a switch is not told as the earlier player's.
	 */
	void RefreshIfAnotherPlays(const std::shared_ptr<krtu::Client>& Held)
	{
		const krtu::PlayerTurn Turn = Held->playerTurn();
		if (bHolding)
		{
			if (Turn.subject == HeldTurn.subject && Turn.generation == HeldTurn.generation)
			{
				return;
			}
			bHolding = false;
			bSentOnce = false;
		}
		if (bSentOnce && Turn.subject == SentTurn.subject && Turn.generation == SentTurn.generation)
		{
			return;
		}
		SentTurn = Turn;
		RefreshGameData(Held->crashSetup());
	}

	void ClearForChange(const krtu::PlayerTurn& Turn)
	{
		bHolding = true;
		HeldTurn = Turn;
		bSentOnce = true;
		SentSession = FString();
		bSentStatistics = false;
		FGenericCrashContext::SetGameData(TEXT("KrtuworksSession"), FString());
		FGenericCrashContext::SetGameData(TEXT("KrtuworksTelemetry"), TEXT("0"));
	}

	void RefreshGameData(const krtu::CrashSetup& Setup)
	{
		const FString Session = Setup.sessionId ? ToFString(*Setup.sessionId) : FString();
		if (bSentOnce && Session == SentSession && Setup.statistics == bSentStatistics)
		{
			return;
		}
		bSentOnce = true;
		SentSession = Session;
		bSentStatistics = Setup.statistics;
		FGenericCrashContext::SetGameData(TEXT("KrtuworksSession"), Session);
		FGenericCrashContext::SetGameData(TEXT("KrtuworksTelemetry"), Setup.statistics ? TEXT("1") : TEXT("0"));
	}

	/** The frames of a stack named as the studio's symbols read them: module and offset always, names where the engine has them. */
	std::vector<krtu::CrashFrame> NameFrames(const std::vector<uint64>& Addresses) const
	{
		FPlatformStackWalk::InitStackWalking();
		std::vector<krtu::CrashFrame> Frames;
		for (const uint64 Address : Addresses)
		{
			FProgramCounterSymbolInfo Info;
			FPlatformStackWalk::ProgramCounterToSymbolInfo(Address, Info);
			krtu::CrashFrame Frame;
			if (Info.FunctionName[0] != 0)
			{
				Frame.function = std::string(Info.FunctionName);
			}
			if (Info.ModuleName[0] != 0)
			{
				Frame.module = BaseName(Info.ModuleName);
			}
			if (Info.Filename[0] != 0)
			{
				Frame.file = std::string(Info.Filename);
			}
			if (Info.LineNumber > 0)
			{
				Frame.line = static_cast<int>(Info.LineNumber);
			}
			Frame.moduleOffset = HexOffset(Info.OffsetInModule);
			const std::string Where = Frame.module.value_or("") + " " + Frame.file.value_or("");
			Frame.inApp = !ProjectName.empty() && Where.find(ProjectName) != std::string::npos;
			Frames.push_back(std::move(Frame));
		}
		return Frames;
	}

	void SendCrash(krtu::CrashInput Input)
	{
		if (!bStopping.load() && Report)
		{
			Report(std::move(Input));
		}
	}

	/** An ensure ran: the stack is taken here (cheap), named and sent on a thread of its own. */
	void OnEnsure(const std::weak_ptr<FImpl>& Self)
	{
		uint64 Addresses[MaxStackDepth] = {};
		const uint32 Count = FPlatformStackWalk::CaptureStackBackTrace(Addresses, MaxStackDepth);
		std::vector<uint64> Stack(Addresses, Addresses + Count);
		std::string Message;
		{
			std::lock_guard<std::mutex> Lock(LineMutex);
			Message = LastError;
		}
		// Whose the ensure is, read as it fails: naming the stack takes a while, and another player may sign in meanwhile.
		std::optional<krtu::CrashContext> Context;
		if (const std::shared_ptr<krtu::Client> Held = Client.lock())
		{
			Context = Held->crashContext();
		}
		Async(EAsyncExecution::Thread, [Self, Stack = std::move(Stack), Message = std::move(Message), Context = std::move(Context)]() {
			const std::shared_ptr<FImpl> Held = Self.lock();
			if (!Held)
			{
				return;
			}
			krtu::CrashInput Input;
			Input.kind = "ASSERT";
			Input.type = "Ensure";
			Input.message = Message.empty() ? std::string("An ensure failed") : Message;
			Input.handled = true;
			Input.frames = Held->NameFrames(Stack);
			Input.context = Context;
			Held->SendCrash(std::move(Input));
		});
	}

	/** Once a second on the game thread: the stamp the hang watch reads, the engine's crash data, the log, memory, a frame. */
	void Poll(const std::shared_ptr<krtu::Client>& Held)
	{
		const double Now = FPlatformTime::Seconds();
		const krtu::CrashSetup Setup = Held->crashSetup();
		if (!bHolding)
		{
			RefreshGameData(Setup);
		}

		std::vector<FLine> Pending;
		{
			std::lock_guard<std::mutex> Lock(LineMutex);
			Pending.swap(Lines);
		}
		const bool bLow = bLowMemory.exchange(false);
		krtu::CrashMemory Memory;
		const bool bMemoryDue = bLow || Now >= NextMemory;
		if (bMemoryDue)
		{
			NextMemory = Now + MemorySeconds;
			const FPlatformMemoryStats Stats = FPlatformMemory::GetStats();
			Memory.usedMb = static_cast<int>(Stats.UsedPhysical / (1024 * 1024));
			Memory.availableMb = static_cast<int>(Stats.AvailablePhysical / (1024 * 1024));
			Memory.lowMemory = bLow;
		}
		if (!Pending.empty() || bMemoryDue)
		{
			Async(EAsyncExecution::Thread, [Held, Pending = std::move(Pending), Memory, bMemoryDue]() {
				for (const FLine& Line : Pending)
				{
					Held->atMoment(Line.Moment, [&] { Held->log(Line.Text); });
				}
				if (bMemoryDue)
				{
					Held->noteCrashMemory(Memory);
				}
			});
		}

		if (Setup.media && bForeground.load() && Now >= NextFrame && !bCapturing.exchange(true))
		{
			NextFrame = Now + 1.0 / static_cast<double>(Setup.settings.framesPerSecond > 0 ? Setup.settings.framesPerSecond : 1);
			const std::weak_ptr<krtu::Client> WeakClient = Held;
			// The frame is for the player in front of the screen now: the call moment is taken on the game thread.
			const krtu::CallMoment Moment = Held->callMoment();
			const krtu::PlayerTurn Turn = Held->playerTurn();
			// The flag is reset on the game thread when the picture comes (or the engine gives none). The engine
			// draws it at the end of a later frame: when anyone else played in between (A to B and back to A
			// included), the picture may show them and it is dropped.
			KrtuworksScreenshot::CaptureScaled(FrameQuality, FrameEdge, [Weak = SelfRef, WeakClient, Moment, Turn](TArray<uint8> Bytes) {
				if (const std::shared_ptr<FImpl> Me = Weak.lock())
				{
					Me->bCapturing.store(false);
				}
				const std::shared_ptr<krtu::Client> Alive = WeakClient.lock();
				if (Alive && Bytes.Num() > 0 && KrtuworksTurns::StillPlays(*Alive, Turn))
				{
					Async(EAsyncExecution::Thread, [Alive, Moment, Image = KrtuworksConvert::ToBytes(Bytes)]() { Alive->atMoment(Moment, [&] { Alive->addCrashFrame(Image); }); });
				}
			});
		}
		else if (!Setup.media)
		{
			NextFrame = 0.0;
		}
	}

	/** A game thread that stops stamping while the app is in front for the studio's threshold is a hang. */
	void WatchHangs()
	{
		double HungUntil = 0.0;
		std::unique_lock<std::mutex> Lock(WakeMutex);
		while (!bStopping.load())
		{
			Wake.wait_for(Lock, std::chrono::seconds(1), [this] { return bStopping.load(); });
			if (bStopping.load())
			{
				return;
			}
			if (!bForeground.load() || FPlatformMisc::IsDebuggerPresent())
			{
				continue;
			}
			const std::shared_ptr<krtu::Client> Held = Client.lock();
			if (!Held)
			{
				continue;
			}
			const krtu::CrashSetup Setup = Held->crashSetup();
			const double Now = FPlatformTime::Seconds();
			const double Gap = Now - LastStamp.load();
			if (!Setup.enabled || Gap < static_cast<double>(Setup.settings.hangSeconds) || Now < HungUntil)
			{
				continue;
			}
			HungUntil = Now + HangRepeatSeconds;
			char Seconds[32];
			std::snprintf(Seconds, sizeof Seconds, "%.1f", Gap);
			krtu::CrashInput Input;
			Input.kind = "HANG";
			Input.type = "Hang";
			Input.message = std::string("The game thread stopped for ") + Seconds + " s";
			Input.handled = true;
			Input.context = Held->crashContext();
			SendCrash(std::move(Input));
		}
	}
};

namespace
{
	/** Errors in the engine's log go to the core's log ring (never reported by themselves); the SDK's own lines are left out. */
	class FErrorLogRing : public FOutputDevice
	{
	public:
		FErrorLogRing(std::function<void(const std::string&)> InNote) : Note(std::move(InNote)), Own(TEXT("LogKrtuworks")) {}

		virtual void Serialize(const TCHAR* Text, ELogVerbosity::Type Verbosity, const FName& Category) override
		{
			const ELogVerbosity::Type Level = static_cast<ELogVerbosity::Type>(Verbosity & ELogVerbosity::VerbosityMask);
			if ((Level != ELogVerbosity::Error && Level != ELogVerbosity::Fatal) || Category == Own || bInside)
			{
				return;
			}
			bInside = true;
			Note("[" + ToStd(Category.ToString()) + "] " + ToStd(FString(Text)));
			bInside = false;
		}

		virtual bool CanBeUsedOnAnyThread() const override { return true; }

	private:
		std::function<void(const std::string&)> Note;
		FName Own;
		static thread_local bool bInside;
	};

	thread_local bool FErrorLogRing::bInside = false;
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
	const std::shared_ptr<FImpl> Self = std::make_shared<FImpl>();
	const std::weak_ptr<FImpl> Weak = Self;
	Self->SelfRef = Self;
	Self->Client = Options.Client;
	Self->Report = std::move(Options.Report);
	Self->ProjectName = ToStd(FString(FApp::GetProjectName()));
	Self->LastStamp.store(FPlatformTime::Seconds());
	Impl = Self;
	Gate->Open([Weak](const krtu::PlayerTurn& Leaving) {
		if (const std::shared_ptr<FImpl> Held = Weak.lock())
		{
			Held->ClearForChange(Leaving);
		}
	});

	FGenericCrashContext::SetGameData(TEXT("KrtuworksBuild"), Options.Build);
	FGenericCrashContext::SetGameData(TEXT("KrtuworksPlatform"), Options.Platform);
	Self->RefreshIfAnotherPlays(Options.Client);

	Self->Device = TUniquePtr<FOutputDevice>(new FErrorLogRing([Weak](const std::string& Line) {
		if (const std::shared_ptr<FImpl> Held = Weak.lock())
		{
			Held->NoteLine(Line, true);
		}
	}));
	GLog->AddOutputDevice(Self->Device.Get());

	Self->EnsureHandle = FCoreDelegates::OnHandleSystemEnsure.AddLambda([Weak]() {
		if (const std::shared_ptr<FImpl> Held = Weak.lock())
		{
			Held->OnEnsure(Weak);
		}
	});
	// Only flags: these run where memory is short, so nothing is allocated or written here; the next poll tells the core.
	Self->TrimHandle = FCoreDelegates::GetMemoryTrimDelegate().AddLambda([Weak]() {
		if (const std::shared_ptr<FImpl> Held = Weak.lock())
		{
			Held->bLowMemory.store(true);
		}
	});
	Self->OutOfMemoryHandle = FCoreDelegates::GetOutOfMemoryDelegate().AddLambda([Weak]() {
		if (const std::shared_ptr<FImpl> Held = Weak.lock())
		{
			Held->bLowMemory.store(true);
		}
	});
	Self->Ticker = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([Weak](float) {
		const std::shared_ptr<FImpl> Held = Weak.lock();
		if (!Held || Held->bStopping.load())
		{
			return false;
		}
		const double Now = FPlatformTime::Seconds();
		Held->LastStamp.store(Now);
		if (const std::shared_ptr<krtu::Client> Alive = Held->Client.lock())
		{
			Held->RefreshIfAnotherPlays(Alive);
			if (Now >= Held->NextPoll)
			{
				Held->NextPoll = Now + PollSeconds;
				Held->Poll(Alive);
			}
		}
		return true;
	}));
	Self->HangThread = std::thread([Self]() { Self->WatchHangs(); });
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
	Self->bStopping.store(true);
	FCoreDelegates::OnHandleSystemEnsure.Remove(Self->EnsureHandle);
	FCoreDelegates::GetMemoryTrimDelegate().Remove(Self->TrimHandle);
	FCoreDelegates::GetOutOfMemoryDelegate().Remove(Self->OutOfMemoryHandle);
	FTSTicker::GetCoreTicker().RemoveTicker(Self->Ticker);
	if (Self->Device)
	{
		GLog->RemoveOutputDevice(Self->Device.Get());
	}
	{
		std::lock_guard<std::mutex> Lock(Self->WakeMutex);
	}
	Self->Wake.notify_all();
	if (Self->HangThread.joinable())
	{
		Self->HangThread.join();
	}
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
		Impl->LastStamp.store(FPlatformTime::Seconds());
	}
	Impl->bForeground.store(bForeground);
}
