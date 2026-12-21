#include "KrtuworksNodes.h"

#include "KrtuworksCore/Client.h"
#include "KrtuworksSubsystem.h"

UKrtuworksValidate* UKrtuworksValidate::Validate(const UObject* WorldContextObject)
{
	UKrtuworksValidate* Node = NewObject<UKrtuworksValidate>();
	Node->Attach(WorldContextObject);
	return Node;
}

void UKrtuworksValidate::Activate()
{
	if (!Subsystem.IsValid())
	{
		FKrtuworksError Error;
		Error.Code = TEXT("not_ready");
		Error.Message = TEXT("No game instance: the validator runs in Play In Editor or a game.");
		Fail(Error);
		return;
	}
	TWeakObjectPtr<UKrtuworksValidate> Self(this);
	Subsystem->Validate([Self](const FKrtuworksValidationReport& Report) {
		if (Self.IsValid())
		{
			Self->OnSuccess.Broadcast(Report);
			Self->SetReadyToDestroy();
		}
	});
}
