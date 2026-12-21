#include "KrtuworksSubsystem.h"

#include "KrtuworksConvert.h"

using KrtuworksConvert::ToFString;
using KrtuworksConvert::ToStd;

FKrtuworksGate UKrtuworksSubsystem::GetGate() const
{
	return Client ? KrtuworksConvert::ToGate(Client->getGate()) : FKrtuworksGate();
}

TMap<FString, bool> UKrtuworksSubsystem::GetModuleStates() const
{
	TMap<FString, bool> States;
	if (Client)
	{
		for (const auto& Entry : Client->moduleStates())
		{
			States.Add(ToFString(Entry.first), Entry.second);
		}
	}
	return States;
}

FString UKrtuworksSubsystem::GetConfigString(const FString& Key, const FString& Fallback) const
{
	return Client ? ToFString(Client->value<std::string>(ToStd(Key), ToStd(Fallback))) : Fallback;
}

double UKrtuworksSubsystem::GetConfigNumber(const FString& Key, double Fallback) const
{
	return Client ? Client->value<double>(ToStd(Key), Fallback) : Fallback;
}

bool UKrtuworksSubsystem::GetConfigBool(const FString& Key, bool Fallback) const
{
	return Client ? Client->value<bool>(ToStd(Key), Fallback) : Fallback;
}

FString UKrtuworksSubsystem::GetConfigJson(const FString& Key) const
{
	return Client ? ToFString(Client->value(ToStd(Key)).dump()) : FString(TEXT("null"));
}
