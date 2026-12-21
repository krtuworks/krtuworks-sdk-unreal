#include "KrtuworksSubsystem.h"

#include "KrtuworksConvert.h"

void UKrtuworksSubsystem::EnqueueWrite(TFunction<void(krtu::Client&)> Write)
{
	if (!Client || !Writes)
	{
		return;
	}
	// Who plays and the time are taken now: the pipe runs the write later, and a write made before a player switch stays with the first player.
	EnqueueWriteAt(Client->callMoment(), MoveTemp(Write));
}

void UKrtuworksSubsystem::EnqueueWriteAt(const krtu::CallMoment& Moment, TFunction<void(krtu::Client&)> Write)
{
	std::shared_ptr<krtu::Client> Held = Client;
	if (!Held || !Writes)
	{
		return;
	}
	Writes->Launch(TEXT("KrtuworksWrite"), [Held, Moment, Write = MoveTemp(Write)]() {
		try
		{
			Held->atMoment(Moment, [&Held, &Write]() { Write(*Held); });
		}
		catch (...)
		{
			const FKrtuworksError Error = KrtuworksConvert::CurrentError();
			UE_LOG(LogKrtuworks, Warning, TEXT("Krtuworks: %s (%s)"), *Error.Message, *Error.Code);
		}
	});
}
