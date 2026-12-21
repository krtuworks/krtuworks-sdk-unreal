#include "KrtuworksCrashGameData.h"

#include "GenericPlatform/GenericPlatformCrashContext.h"
#include "KrtuworksConvert.h"

using KrtuworksConvert::ToFString;

/**
 * The engine's crash reporter is told which session and statistics choice a crash belongs to (game thread). The
 * player's turn is looked at every frame: once another player plays, the fields change in that frame, not at
 * the next poll, so a hard crash after a switch is not told as the earlier player's.
 */
void FKrtuworksCrashGameData::RefreshIfAnotherPlays(const std::shared_ptr<krtu::Client>& Held)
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

void FKrtuworksCrashGameData::ClearForChange(const krtu::PlayerTurn& Turn)
{
	bHolding = true;
	HeldTurn = Turn;
	bSentOnce = true;
	SentSession = FString();
	bSentStatistics = false;
	FGenericCrashContext::SetGameData(TEXT("KrtuworksSession"), FString());
	FGenericCrashContext::SetGameData(TEXT("KrtuworksTelemetry"), TEXT("0"));
}

void FKrtuworksCrashGameData::RefreshUnlessHolding(const krtu::CrashSetup& Setup)
{
	if (!bHolding)
	{
		RefreshGameData(Setup);
	}
}

void FKrtuworksCrashGameData::RefreshGameData(const krtu::CrashSetup& Setup)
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
