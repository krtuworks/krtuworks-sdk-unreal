#include "KrtuworksSubsystem.h"

#include "KrtuworksConvert.h"

using KrtuworksConvert::ToStd;

bool UKrtuworksSubsystem::Track(const FString& Type, const FKrtuworksEventData& Data)
{
	if (!Client)
	{
		return false;
	}
	try
	{
		return Client->track(ToStd(Type), KrtuworksConvert::ToJson(Data));
	}
	catch (...)
	{
		UE_LOG(LogKrtuworks, Warning, TEXT("Krtuworks: event \"%s\" not kept: %s"), *Type, *KrtuworksConvert::CurrentError().Message);
		return false;
	}
}

bool UKrtuworksSubsystem::TrackAt(const FString& Type, const FKrtuworksEventData& Data, const FKrtuworksPosition& Position)
{
	if (!Client)
	{
		return false;
	}
	try
	{
		return Client->track(ToStd(Type), KrtuworksConvert::ToJson(Data), KrtuworksConvert::ToPosition(Position));
	}
	catch (...)
	{
		UE_LOG(LogKrtuworks, Warning, TEXT("Krtuworks: event \"%s\" not kept: %s"), *Type, *KrtuworksConvert::CurrentError().Message);
		return false;
	}
}

void UKrtuworksSubsystem::ReportError(const FString& Message, const FString& Kind, const FString& Fingerprint, bool bHandled)
{
	std::optional<std::string> Print;
	if (!Fingerprint.IsEmpty())
	{
		Print = ToStd(Fingerprint);
	}
	EnqueueWrite([Text = ToStd(Message), KindName = ToStd(Kind), Print, bHandled](krtu::Client& C) { C.error(Text, KindName, Print, bHandled); });
}

void UKrtuworksSubsystem::Log(const FString& Message)
{
	EnqueueWrite([Text = ToStd(Message)](krtu::Client& C) { C.log(Text); });
}
