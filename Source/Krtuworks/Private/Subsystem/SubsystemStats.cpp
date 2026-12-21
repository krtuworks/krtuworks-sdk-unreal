#include "KrtuworksSubsystem.h"

#include "KrtuworksConvert.h"

using KrtuworksConvert::ToStd;

void UKrtuworksSubsystem::IncrementStat(const FString& Key, double By)
{
	EnqueueWrite([StatKey = ToStd(Key), By](krtu::Client& C) { C.incrementStat(StatKey, By); });
}

void UKrtuworksSubsystem::SetStat(const FString& Key, double Value)
{
	EnqueueWrite([StatKey = ToStd(Key), Value](krtu::Client& C) { C.setStat(StatKey, Value); });
}

void UKrtuworksSubsystem::UnlockAchievement(const FString& Key)
{
	EnqueueWrite([AchievementKey = ToStd(Key)](krtu::Client& C) { C.unlockAchievement(AchievementKey); });
}

void UKrtuworksSubsystem::SubmitScore(const FString& Key, int64 Value, const TArray<uint8>& Details)
{
	std::optional<std::string> Bytes;
	if (Details.Num() > 0)
	{
		Bytes = KrtuworksConvert::ToBytes(Details);
	}
	EnqueueWrite([BoardKey = ToStd(Key), Value, Bytes](krtu::Client& C) { C.submitScore(BoardKey, Value, Bytes); });
}
