#include "KrtuworksServer.h"

#if (defined(UE_SERVER) && UE_SERVER) || WITH_EDITOR

#include "KrtuworksConvert.h"
#include "UnrealHttpTransport.h"

std::shared_ptr<krtu::ServerBots> MakeServerBots(const FString& Slug, const FString& ClientId, const FString& ClientSecret)
{
	return std::make_shared<krtu::ServerBots>(std::make_shared<FUnrealHttpTransport>(), KrtuworksConvert::ToStd(Slug), krtu::ServerCredential{KrtuworksConvert::ToStd(ClientId), KrtuworksConvert::ToStd(ClientSecret)});
}

#endif
