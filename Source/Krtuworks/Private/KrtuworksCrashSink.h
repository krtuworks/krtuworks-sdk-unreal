#pragma once

#include "CoreMinimal.h"
#include "KrtuworksCore/Client.h"

#include <atomic>
#include <memory>

/** What the parts of the crash watch share: the client, where a crash goes, and whether the watch is in front or stopping. */
struct FKrtuworksCrashSink
{
	std::weak_ptr<krtu::Client> Client;
	/** Hands a crash to the core off the game thread (Subsystem's run helpers). */
	TFunction<void(krtu::CrashInput)> Report;
	std::atomic<bool> bForeground{true};
	std::atomic<bool> bStopping{false};

	/** Hands the crash on unless the watch is stopping. */
	void Send(krtu::CrashInput Input);
};
