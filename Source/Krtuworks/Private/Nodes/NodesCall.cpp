#include "KrtuworksNodes.h"

#include "KrtuworksConvert.h"
#include "KrtuworksCore/Client.h"
#include "KrtuworksSubsystem.h"
#include "Nodes/CallOperations.h"

#include <stdexcept>

using KrtuworksCall::RunOperation;
using KrtuworksConvert::ToFString;
using KrtuworksConvert::ToStd;

UKrtuworksCall* UKrtuworksCall::Call(const UObject* WorldContextObject, const FString& Operation, const FString& ArgumentsJson)
{
	UKrtuworksCall* Node = NewObject<UKrtuworksCall>();
	Node->Operation = Operation;
	Node->ArgumentsJson = ArgumentsJson;
	Node->Attach(WorldContextObject);
	return Node;
}

void UKrtuworksCall::Activate()
{
	if (FailIfNotReady())
	{
		return;
	}
	TWeakObjectPtr<UKrtuworksCall> Self(this);
	Subsystem->Run<std::string>(
		[Name = ToStd(Operation), Text = ToStd(ArgumentsJson)](krtu::Client& C) {
			const std::optional<krtu::Json> Arguments = krtu::Json::parse(Text.empty() ? std::string("{}") : Text);
			if (!Arguments || !Arguments->isObject())
			{
				throw std::invalid_argument("the arguments are a JSON object");
			}
			return RunOperation(C, Name, *Arguments).dump();
		},
		[Self](const std::string& Result) {
			if (Self.IsValid())
			{
				Self->OnSuccess.Broadcast(ToFString(Result));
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
