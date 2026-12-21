#include "KrtuworksSubsystem.h"

#include "HAL/PlatformTime.h"
#include "KrtuworksConvert.h"

using KrtuworksConvert::ToStd;

void UKrtuworksSubsystem::LevelStart(const FKrtuworksLevel& Level)
{
	EnqueueWrite([Ref = KrtuworksConvert::ToLevel(Level)](krtu::Client& C) { C.levelStart(Ref); });
}

void UKrtuworksSubsystem::LevelComplete(bool bHasScore, double Score)
{
	EnqueueWrite([bHasScore, Score](krtu::Client& C) { C.levelComplete(bHasScore ? std::optional<double>(Score) : std::nullopt); });
}

void UKrtuworksSubsystem::LevelFail(bool bHasScore, double Score)
{
	EnqueueWrite([bHasScore, Score](krtu::Client& C) { C.levelFail(bHasScore ? std::optional<double>(Score) : std::nullopt); });
}

void UKrtuworksSubsystem::LevelQuit()
{
	EnqueueWrite([](krtu::Client& C) { C.levelQuit(); });
}

void UKrtuworksSubsystem::LevelCheckpoint(const FString& Name)
{
	EnqueueWrite([Checkpoint = ToStd(Name)](krtu::Client& C) { C.levelCheckpoint(Checkpoint); });
}

void UKrtuworksSubsystem::LevelRestart()
{
	EnqueueWrite([](krtu::Client& C) { C.levelRestart(); });
}

void UKrtuworksSubsystem::Death(const FString& Cause, const FString& Enemy, bool bHasPosition, const FKrtuworksPosition& Position)
{
	std::optional<std::string> EnemyName;
	if (!Enemy.IsEmpty())
	{
		EnemyName = ToStd(Enemy);
	}
	std::optional<krtu::EventPosition> Place;
	if (bHasPosition)
	{
		Place = KrtuworksConvert::ToPosition(Position);
	}
	EnqueueWrite([CauseName = ToStd(Cause), EnemyName, Place](krtu::Client& C) { C.death(CauseName, EnemyName, Place); });
}

void UKrtuworksSubsystem::SamplePosition(const FKrtuworksPosition& Position)
{
	// Called every frame: the core's active clock moves in whole seconds, so one look a second is all it can use.
	const double Now = FPlatformTime::Seconds();
	if (Now < NextPositionLook)
	{
		return;
	}
	NextPositionLook = Now + 1.0;
	EnqueueWrite([Place = KrtuworksConvert::ToPosition(Position)](krtu::Client& C) { C.samplePosition(Place); });
}
