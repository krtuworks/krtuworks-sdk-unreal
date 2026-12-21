#include "KrtuworksNodes.h"

#include "Engine/GameInstance.h"
#include "Kismet/GameplayStatics.h"
#include "KrtuworksCore/Client.h"
#include "KrtuworksSubsystem.h"

// ── UKrtuworksNode ──────────────────────────────────────────────────────

void UKrtuworksNode::Attach(const UObject* WorldContextObject)
{
	if (UGameInstance* GameInstance = UGameplayStatics::GetGameInstance(WorldContextObject))
	{
		Subsystem = GameInstance->GetSubsystem<UKrtuworksSubsystem>();
		RegisterWithGameInstance(GameInstance);
	}
}

void UKrtuworksNode::Fail(const FKrtuworksError& Error)
{
	OnFailure.Broadcast(Error);
	SetReadyToDestroy();
}

bool UKrtuworksNode::FailIfNotReady()
{
	if (Subsystem.IsValid() && Subsystem->IsReady())
	{
		return false;
	}
	FKrtuworksError Error;
	Error.Code = TEXT("not_ready");
	Error.Message = TEXT("The Krtuworks SDK did not start: see the log (krtuworks-config.json).");
	Fail(Error);
	return true;
}
