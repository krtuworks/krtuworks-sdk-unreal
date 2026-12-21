#include "KrtuworksCrashPoll.h"

#include "Async/Async.h"
#include "HAL/PlatformMemory.h"
#include "HAL/PlatformTime.h"
#include "KrtuworksConvert.h"
#include "KrtuworksScreenshot.h"
#include "KrtuworksTurns.h"

namespace
{
	constexpr double MemorySeconds = 5.0;
	constexpr int32 FrameEdge = 640;
	constexpr int32 FrameQuality = 60;
}

FKrtuworksCrashPoll::FKrtuworksCrashPoll(FKrtuworksCrashSink& InSink, FKrtuworksCrashGameData& InGameData, FKrtuworksCrashLog& InLog) : Sink(InSink), GameData(InGameData), Log(InLog)
{
}

void FKrtuworksCrashPoll::NoteLowMemory()
{
	bLowMemory.store(true);
}

/** Once a second on the game thread: the stamp the hang watch reads, the engine's crash data, the log, memory, a frame. */
void FKrtuworksCrashPoll::Poll(const std::shared_ptr<krtu::Client>& Held)
{
	const double Now = FPlatformTime::Seconds();
	const krtu::CrashSetup Setup = Held->crashSetup();
	GameData.RefreshUnlessHolding(Setup);

	std::vector<FKrtuworksCrashLog::FLine> Pending = Log.TakeLines();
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
			for (const FKrtuworksCrashLog::FLine& Line : Pending)
			{
				Held->atMoment(Line.Moment, [&] { Held->log(Line.Text); });
			}
			if (bMemoryDue)
			{
				Held->noteCrashMemory(Memory);
			}
		});
	}

	if (!Setup.media || !Sink.bForeground.load())
	{
		// Nothing is taken while the module or the pictures are off, or while the game is in the background.
		Frames.Stop();
		if (!Setup.media)
		{
			NextFrame = 0.0;
		}
		return;
	}
	if (Frames.IsWaiting())
	{
		FIntPoint Size;
		TArray<FColor> Colors;
		if (Frames.Take(Now, Size, Colors))
		{
			DeliverFrame(Held, Size, std::move(Colors));
		}
	}
	if (!Frames.IsWaiting() && Now >= NextFrame)
	{
		NextFrame = Now + 1.0 / static_cast<double>(Setup.settings.framesPerSecond > 0 ? Setup.settings.framesPerSecond : 1);
		// The frame is for the player in front of the screen now: the call moment is taken on the game thread.
		AskedMoment = Held->callMoment();
		AskedTurn = Held->playerTurn();
		if (!Frames.Request(FrameEdge, Now))
		{
			AskedMoment.reset();
			AskedTurn.reset();
		}
	}
}

/** The frame that came goes to the report when the player who was in front of the screen when it was asked for still is. */
void FKrtuworksCrashPoll::DeliverFrame(const std::shared_ptr<krtu::Client>& Held, const FIntPoint& Size, TArray<FColor> Colors)
{
	if (!AskedMoment || !AskedTurn || !KrtuworksTurns::StillPlays(*Held, *AskedTurn))
	{
		return;
	}
	const std::weak_ptr<krtu::Client> WeakClient = Held;
	KrtuworksScreenshot::Encode(Size.X, Size.Y, std::move(Colors), FrameQuality, [WeakClient, Moment = *AskedMoment](TArray<uint8> Bytes) {
		if (const std::shared_ptr<krtu::Client> Alive = WeakClient.lock(); Alive && Bytes.Num() > 0)
		{
			Async(EAsyncExecution::Thread, [Alive, Moment, Image = KrtuworksConvert::ToBytes(Bytes)]() { Alive->atMoment(Moment, [&] { Alive->addCrashFrame(Image); }); });
		}
	});
}
