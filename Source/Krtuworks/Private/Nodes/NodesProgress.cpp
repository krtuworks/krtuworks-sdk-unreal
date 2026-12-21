#include "KrtuworksNodes.h"

#include "KrtuworksConvert.h"
#include "KrtuworksCore/Client.h"
#include "KrtuworksSubsystem.h"

using KrtuworksConvert::ToStd;

// ── Progress, sending, config ───────────────────────────────────────────

UKrtuworksGetProgress* UKrtuworksGetProgress::GetProgress(const UObject* WorldContextObject)
{
	UKrtuworksGetProgress* Node = NewObject<UKrtuworksGetProgress>();
	Node->Attach(WorldContextObject);
	return Node;
}

void UKrtuworksGetProgress::Activate()
{
	if (FailIfNotReady())
	{
		return;
	}
	TWeakObjectPtr<UKrtuworksGetProgress> Self(this);
	Subsystem->Run<krtu::ProgressView>(
		[](krtu::Client& C) { return C.getProgress(); },
		[Self](const krtu::ProgressView& View) {
			if (Self.IsValid())
			{
				Self->OnSuccess.Broadcast(KrtuworksConvert::ToProgress(View));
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

UKrtuworksSubmitScore* UKrtuworksSubmitScore::SubmitScore(const UObject* WorldContextObject, const FString& Key, int64 Value, const TArray<uint8>& Details)
{
	UKrtuworksSubmitScore* Node = NewObject<UKrtuworksSubmitScore>();
	Node->Key = Key;
	Node->Value = Value;
	Node->Details = Details;
	Node->Attach(WorldContextObject);
	return Node;
}

void UKrtuworksSubmitScore::Activate()
{
	if (FailIfNotReady())
	{
		return;
	}
	std::optional<std::string> Bytes;
	if (Details.Num() > 0)
	{
		Bytes = KrtuworksConvert::ToBytes(Details);
	}
	TWeakObjectPtr<UKrtuworksSubmitScore> Self(this);
	Subsystem->Run<bool>(
		[BoardKey = ToStd(Key), Score = Value, Bytes](krtu::Client& C) {
			C.submitScore(BoardKey, Score, Bytes);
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

UKrtuworksGetLeaderboards* UKrtuworksGetLeaderboards::GetLeaderboards(const UObject* WorldContextObject, const FString& Locale)
{
	UKrtuworksGetLeaderboards* Node = NewObject<UKrtuworksGetLeaderboards>();
	Node->Locale = Locale;
	Node->Attach(WorldContextObject);
	return Node;
}

void UKrtuworksGetLeaderboards::Activate()
{
	if (FailIfNotReady())
	{
		return;
	}
	std::optional<std::string> Language;
	if (!Locale.IsEmpty())
	{
		Language = ToStd(Locale);
	}
	TWeakObjectPtr<UKrtuworksGetLeaderboards> Self(this);
	Subsystem->Run<std::vector<krtu::LeaderboardView>>(
		[Language](krtu::Client& C) { return C.getLeaderboards(Language); },
		[Self](const std::vector<krtu::LeaderboardView>& Boards) {
			if (Self.IsValid())
			{
				TArray<FKrtuworksLeaderboard> Out;
				for (const krtu::LeaderboardView& Board : Boards)
				{
					Out.Add(KrtuworksConvert::ToLeaderboard(Board));
				}
				Self->OnSuccess.Broadcast(Out);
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

UKrtuworksGetLeaderboardEntries* UKrtuworksGetLeaderboardEntries::GetLeaderboardEntries(const UObject* WorldContextObject, const FString& Key, const FString& Scope, int32 Limit, int32 Offset, const FString& Period)
{
	UKrtuworksGetLeaderboardEntries* Node = NewObject<UKrtuworksGetLeaderboardEntries>();
	Node->Key = Key;
	Node->Scope = Scope;
	Node->Limit = Limit;
	Node->Offset = Offset;
	Node->Period = Period;
	Node->Attach(WorldContextObject);
	return Node;
}

void UKrtuworksGetLeaderboardEntries::Activate()
{
	if (FailIfNotReady())
	{
		return;
	}
	std::optional<std::string> PeriodKey;
	if (!Period.IsEmpty())
	{
		PeriodKey = ToStd(Period);
	}
	TWeakObjectPtr<UKrtuworksGetLeaderboardEntries> Self(this);
	Subsystem->Run<krtu::LeaderboardPage>(
		[BoardKey = ToStd(Key), PageScope = ToStd(Scope), PageLimit = Limit, PageOffset = Offset, PeriodKey](krtu::Client& C) { return C.getLeaderboardEntries(BoardKey, PageScope, PageLimit, PageOffset, PeriodKey); },
		[Self](const krtu::LeaderboardPage& Page) {
			if (Self.IsValid())
			{
				Self->OnSuccess.Broadcast(KrtuworksConvert::ToLeaderboardPage(Page));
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

UKrtuworksGetLeaderboardPeriods* UKrtuworksGetLeaderboardPeriods::GetLeaderboardPeriods(const UObject* WorldContextObject, const FString& Key, int32 Limit, int32 Offset)
{
	UKrtuworksGetLeaderboardPeriods* Node = NewObject<UKrtuworksGetLeaderboardPeriods>();
	Node->Key = Key;
	Node->Limit = Limit;
	Node->Offset = Offset;
	Node->Attach(WorldContextObject);
	return Node;
}

void UKrtuworksGetLeaderboardPeriods::Activate()
{
	if (FailIfNotReady())
	{
		return;
	}
	TWeakObjectPtr<UKrtuworksGetLeaderboardPeriods> Self(this);
	Subsystem->Run<krtu::LeaderboardPeriods>(
		[BoardKey = ToStd(Key), PageLimit = Limit, PageOffset = Offset](krtu::Client& C) { return C.getLeaderboardPeriods(BoardKey, PageLimit, PageOffset); },
		[Self](const krtu::LeaderboardPeriods& Periods) {
			if (Self.IsValid())
			{
				Self->OnSuccess.Broadcast(KrtuworksConvert::ToLeaderboardPeriods(Periods));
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
