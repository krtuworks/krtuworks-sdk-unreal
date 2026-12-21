#include "KrtuworksNodes.h"

#include "KrtuworksConvert.h"
#include "KrtuworksCore/Client.h"
#include "KrtuworksSubsystem.h"

using KrtuworksConvert::ToFString;
using KrtuworksConvert::ToStd;

// ── Presence ────────────────────────────────────────────────────────────

UKrtuworksSetPresence* UKrtuworksSetPresence::SetPresence(const UObject* WorldContextObject, const FString& Key, const TMap<FString, FString>& Params)
{
	UKrtuworksSetPresence* Node = NewObject<UKrtuworksSetPresence>();
	Node->Key = Key;
	Node->Params = Params;
	Node->Attach(WorldContextObject);
	return Node;
}

void UKrtuworksSetPresence::Activate()
{
	if (FailIfNotReady())
	{
		return;
	}
	std::map<std::string, std::string> Values;
	for (const TPair<FString, FString>& Param : Params)
	{
		Values[ToStd(Param.Key)] = ToStd(Param.Value);
	}
	TWeakObjectPtr<UKrtuworksSetPresence> Self(this);
	Subsystem->Run<krtu::PresenceResult>(
		[StateKey = ToStd(Key), Values](krtu::Client& C) { return C.setPresence(StateKey, Values); },
		[Self](const krtu::PresenceResult& Result) {
			if (Self.IsValid())
			{
				Self->OnSuccess.Broadcast(Result.applied, ToFString(Result.reason));
				Self->SetReadyToDestroy();
			}
		},
		[Self](const FKrtuworksError& Error) {
			if (Self.IsValid())
			{
				Self->Fail(Error);
			}
		});
}

UKrtuworksSetPresenceVisible* UKrtuworksSetPresenceVisible::SetPresenceVisible(const UObject* WorldContextObject, bool bVisible)
{
	UKrtuworksSetPresenceVisible* Node = NewObject<UKrtuworksSetPresenceVisible>();
	Node->bVisible = bVisible;
	Node->Attach(WorldContextObject);
	return Node;
}

void UKrtuworksSetPresenceVisible::Activate()
{
	if (FailIfNotReady())
	{
		return;
	}
	TWeakObjectPtr<UKrtuworksSetPresenceVisible> Self(this);
	Subsystem->Run<bool>(
		[Visible = bVisible](krtu::Client& C) {
			C.setPresenceVisible(Visible);
			return true;
		},
		[Self](const bool&) {
			if (Self.IsValid())
			{
				Self->OnSuccess.Broadcast();
				Self->SetReadyToDestroy();
			}
		},
		[Self](const FKrtuworksError& Error) {
			if (Self.IsValid())
			{
				Self->Fail(Error);
			}
		});
}

UKrtuworksPresenceVisible* UKrtuworksPresenceVisible::PresenceVisible(const UObject* WorldContextObject)
{
	UKrtuworksPresenceVisible* Node = NewObject<UKrtuworksPresenceVisible>();
	Node->Attach(WorldContextObject);
	return Node;
}

void UKrtuworksPresenceVisible::Activate()
{
	if (FailIfNotReady())
	{
		return;
	}
	TWeakObjectPtr<UKrtuworksPresenceVisible> Self(this);
	Subsystem->Run<std::optional<bool>>(
		[](krtu::Client& C) { return C.presenceVisible(); },
		[Self](const std::optional<bool>& Visible) {
			if (Self.IsValid())
			{
				Self->OnSuccess.Broadcast(Visible.has_value(), Visible.value_or(true));
				Self->SetReadyToDestroy();
			}
		},
		[Self](const FKrtuworksError& Error) {
			if (Self.IsValid())
			{
				Self->Fail(Error);
			}
		});
}
