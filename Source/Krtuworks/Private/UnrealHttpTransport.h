#pragma once

#include "CoreMinimal.h"
#include "KrtuworksCore/Http.h"

#include <atomic>
#include <condition_variable>
#include <mutex>

/**
 * The core's HTTP through the engine's HTTP module. send() blocks the SDK thread that calls it until the
 * answer is complete; the engine finishes requests on the game thread, so it must never be called from there
 * (it refuses to, rather than wait forever).
 */
class FUnrealHttpTransport : public krtu::HttpTransport
{
public:
	krtu::HttpAnswer send(const krtu::HttpCall& Call) override;
	/** No call starts from now on and the ones waiting end as `network_error`; returns once none is inside `send` (at most a few seconds). */
	void close() override;

private:
	std::mutex Mutex;
	std::condition_variable Left;
	std::atomic<bool> bClosed{false};
	int InSend = 0;
};
