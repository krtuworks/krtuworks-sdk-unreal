#pragma once

#include "CoreMinimal.h"
#include "KrtuworksCrashSink.h"

#include <atomic>
#include <condition_variable>
#include <mutex>
#include <thread>

/** A game thread that stops stamping while the app is in front for the studio's threshold is a hang: this thread tells the core. */
class FKrtuworksCrashHangs
{
public:
	explicit FKrtuworksCrashHangs(FKrtuworksCrashSink& InSink);

	/** The game thread was alive at `Seconds` (FPlatformTime). */
	void Stamp(double Seconds);
	void Start();
	/** Waits for the watch's own thread to end. */
	void Stop();

private:
	/** A game thread that stops stamping while the app is in front for the studio's threshold is a hang. */
	void WatchHangs();

	FKrtuworksCrashSink& Sink;
	std::atomic<double> LastStamp{0.0};
	std::thread HangThread;
	std::mutex WakeMutex;
	std::condition_variable Wake;
};
