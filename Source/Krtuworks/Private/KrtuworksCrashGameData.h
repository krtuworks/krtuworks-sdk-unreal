#pragma once

#include "CoreMinimal.h"
#include "KrtuworksCore/Client.h"

#include <memory>

/** What the engine's crash reporter is told about the player in front: the session and the statistics choice a hard crash is told as. Game thread only. */
class FKrtuworksCrashGameData
{
public:
	/**
	 * The engine's crash reporter is told which session and statistics choice a crash belongs to (game thread). The
	 * player's turn is looked at every frame: once another player plays, the fields change in that frame, not at
	 * the next poll, so a hard crash after a switch is not told as the earlier player's.
	 */
	void RefreshIfAnotherPlays(const std::shared_ptr<krtu::Client>& Held);
	/** The earlier player's fields are cleared and not written back until the change happened. */
	void ClearForChange(const krtu::PlayerTurn& Turn);
	/** Writes the fields again unless a change of player is still waiting. */
	void RefreshUnlessHolding(const krtu::CrashSetup& Setup);

private:
	void RefreshGameData(const krtu::CrashSetup& Setup);

	FString SentSession;
	bool bSentStatistics = false;
	bool bSentOnce = false;
	krtu::PlayerTurn SentTurn;
	/** Cleared for a change of player that has not happened yet: the earlier player's fields are not written back meanwhile. */
	bool bHolding = false;
	krtu::PlayerTurn HeldTurn;
};
