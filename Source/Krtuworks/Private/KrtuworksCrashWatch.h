#pragma once

#include "CoreMinimal.h"
#include "KrtuworksChangeGate.h"
#include "KrtuworksCore/Client.h"

#include <memory>

/**
 * The engine's side of crash reports. Fatal crashes go through the engine's crash reporter (the server reads its
 * dump); this tells that reporter which report, session, build, platform and statistics choice the crash belongs
 * to, and watches what the core cannot see: ensures, hangs of the game thread, errors in the log, low memory, and
 * the frames of the screen that go with a report. Everything it hands the core goes off the game thread.
 */
class FKrtuworksCrashWatch
{
public:
	struct FOptions
	{
		std::shared_ptr<krtu::Client> Client;
		FString Platform;
		FString Build;
		/** Hands a crash to the core off the game thread (Subsystem's run helpers). */
		TFunction<void(krtu::CrashInput)> Report;
	};

	FKrtuworksCrashWatch();
	~FKrtuworksCrashWatch();

	/** Game thread. */
	void Start(FOptions Options);
	/** Game thread; waits for the watch's own thread to end. */
	void Stop();
	void SetForeground(bool bForeground);
	/**
	 * Any thread, right before another player takes over (the core's player-changing hook): returns once the crash
	 * reporter's session and statistics choice are cleared, which happens on the game thread; they stay clear until
	 * the new player plays, so a hard crash from here on is never told as the earlier player's. Off the game thread
	 * it waits for the game thread however long that takes (KrtuworksChangeGate.h); a stop lets it go.
	 */
	void ForgetPlayer(const krtu::PlayerTurn& Leaving);

private:
	struct FImpl;
	std::shared_ptr<FImpl> Impl;
	/** Made with the watch and never replaced: read from any thread. */
	const std::shared_ptr<KrtuworksChangeGate::FGate> Gate = std::make_shared<KrtuworksChangeGate::FGate>();
};
