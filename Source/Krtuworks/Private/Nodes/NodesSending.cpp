#include "KrtuworksNodes.h"

#include "KrtuworksCore/Client.h"
#include "KrtuworksSubsystem.h"

UKrtuworksFlush* UKrtuworksFlush::Flush(const UObject* WorldContextObject)
{
	UKrtuworksFlush* Node = NewObject<UKrtuworksFlush>();
	Node->Attach(WorldContextObject);
	return Node;
}

void UKrtuworksFlush::Activate()
{
	if (FailIfNotReady())
	{
		return;
	}
	TWeakObjectPtr<UKrtuworksFlush> Self(this);
	Subsystem->Run<bool>(
		[](krtu::Client& C) {
			C.flush();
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

UKrtuworksRefreshConfig* UKrtuworksRefreshConfig::RefreshConfig(const UObject* WorldContextObject)
{
	UKrtuworksRefreshConfig* Node = NewObject<UKrtuworksRefreshConfig>();
	Node->Attach(WorldContextObject);
	return Node;
}

void UKrtuworksRefreshConfig::Activate()
{
	if (FailIfNotReady())
	{
		return;
	}
	TWeakObjectPtr<UKrtuworksRefreshConfig> Self(this);
	Subsystem->Run<bool>(
		[](krtu::Client& C) {
			C.refreshConfig();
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
