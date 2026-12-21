#include "KrtuworksSubsystem.h"

#include "Async/Async.h"
#include "KrtuworksConvert.h"
#include "KrtuworksCore/Validator.h"

void UKrtuworksSubsystem::Validate(TFunction<void(const FKrtuworksValidationReport&)> OnDone)
{
	const krtu::Options Options = ValidatorOptions.value_or(krtu::Options());
	// The round waits on the network: a thread of its own, then the report on the game thread.
	Async(EAsyncExecution::Thread, [Options, OnDone = MoveTemp(OnDone)]() mutable {
		FKrtuworksValidationReport Report = KrtuworksConvert::ToValidationReport(krtu::validate(Options));
		AsyncTask(ENamedThreads::GameThread, [Report = MoveTemp(Report), OnDone = MoveTemp(OnDone)]() {
			for (const FKrtuworksValidationCheck& Check : Report.Checks)
			{
				const FString Why = Check.Detail.IsEmpty() ? FString() : FString::Printf(TEXT(": %s"), *Check.Detail);
				const FString Line = FString::Printf(TEXT("Krtuworks validator %s: %s %s (%s)%s"), *Report.Build, *Check.Status, *Check.Key, *Check.Title, *Why);
				if (Check.Status == TEXT("FAILED"))
				{
					UE_LOG(LogKrtuworks, Error, TEXT("%s"), *Line);
				}
				else if (Check.Status == TEXT("SKIPPED"))
				{
					UE_LOG(LogKrtuworks, Warning, TEXT("%s"), *Line);
				}
				else
				{
					UE_LOG(LogKrtuworks, Log, TEXT("%s"), *Line);
				}
			}
			UE_LOG(LogKrtuworks, Log, TEXT("Krtuworks validator: %s %s."), *Report.Build, Report.bOk ? TEXT("passed") : TEXT("has failed checks"));
			OnDone(Report);
		});
	});
}
