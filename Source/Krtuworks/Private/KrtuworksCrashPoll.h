#pragma once

#include "CoreMinimal.h"
#include "KrtuworksCore/Client.h"
#include "KrtuworksCrashGameData.h"
#include "KrtuworksCrashLog.h"
#include "KrtuworksCrashSink.h"
#include "KrtuworksFrameGrabber.h"

#include <atomic>
#include <memory>
#include <optional>

/** What the game thread looks at once a second: the engine's crash data, the log lines, memory and a frame of the screen. */
class FKrtuworksCrashPoll
{
public:
	FKrtuworksCrashPoll(FKrtuworksCrashSink& InSink, FKrtuworksCrashGameData& InGameData, FKrtuworksCrashLog& InLog);

	/** Any thread, from where memory is short: only a flag; the next poll tells the core. */
	void NoteLowMemory();
	/** Once a second on the game thread. */
	void Poll(const std::shared_ptr<krtu::Client>& Held);

private:
	FKrtuworksCrashSink& Sink;
	FKrtuworksCrashGameData& GameData;
	FKrtuworksCrashLog& Log;
	void DeliverFrame(const std::shared_ptr<krtu::Client>& Held, const FIntPoint& Size, TArray<FColor> Colors);
	std::atomic<bool> bLowMemory{false};
	// Game thread only.
	FKrtuworksFrameGrabber Frames;
	/** Who played, and when, as of the frame being waited for: a picture is the report's only for the player in front of the screen then. */
	std::optional<krtu::CallMoment> AskedMoment;
	std::optional<krtu::PlayerTurn> AskedTurn;
	double NextFrame = 0.0;
	double NextMemory = 0.0;
};
