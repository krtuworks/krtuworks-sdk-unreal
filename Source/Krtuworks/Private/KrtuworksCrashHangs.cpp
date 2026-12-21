#include "KrtuworksCrashHangs.h"

#include "HAL/PlatformMisc.h"
#include "HAL/PlatformTime.h"

#include <chrono>
#include <cstdio>

namespace
{
	constexpr double HangRepeatSeconds = 60.0;
}

FKrtuworksCrashHangs::FKrtuworksCrashHangs(FKrtuworksCrashSink& InSink) : Sink(InSink)
{
}

void FKrtuworksCrashHangs::Stamp(double Seconds)
{
	LastStamp.store(Seconds);
}

void FKrtuworksCrashHangs::Start()
{
	HangThread = std::thread([this]() { WatchHangs(); });
}

void FKrtuworksCrashHangs::Stop()
{
	{
		std::lock_guard<std::mutex> Lock(WakeMutex);
	}
	Wake.notify_all();
	if (HangThread.joinable())
	{
		HangThread.join();
	}
}

/** A game thread that stops stamping while the app is in front for the studio's threshold is a hang. */
void FKrtuworksCrashHangs::WatchHangs()
{
	double HungUntil = 0.0;
	std::unique_lock<std::mutex> Lock(WakeMutex);
	while (!Sink.bStopping.load())
	{
		Wake.wait_for(Lock, std::chrono::seconds(1), [this] { return Sink.bStopping.load(); });
		if (Sink.bStopping.load())
		{
			return;
		}
		if (!Sink.bForeground.load() || FPlatformMisc::IsDebuggerPresent())
		{
			continue;
		}
		const std::shared_ptr<krtu::Client> Held = Sink.Client.lock();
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
		Sink.Send(std::move(Input));
	}
}
