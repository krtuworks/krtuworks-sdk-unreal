#include "KrtuworksNodes.h"

#include "KrtuworksConvert.h"
#include "KrtuworksCore/Client.h"
#include "KrtuworksScreenshot.h"
#include "KrtuworksSubsystem.h"

using KrtuworksConvert::ToFString;
using KrtuworksConvert::ToStd;

UKrtuworksCaptureScreenshot* UKrtuworksCaptureScreenshot::CaptureScreenshot(const UObject* WorldContextObject, int32 Quality)
{
	UKrtuworksCaptureScreenshot* Node = NewObject<UKrtuworksCaptureScreenshot>();
	Node->Quality = Quality;
	Node->Attach(WorldContextObject);
	return Node;
}

void UKrtuworksCaptureScreenshot::Activate()
{
	TWeakObjectPtr<UKrtuworksCaptureScreenshot> Self(this);
	KrtuworksScreenshot::Capture(Quality, [Self](TArray<uint8> Bytes) {
		if (!Self.IsValid())
		{
			return;
		}
		if (Bytes.Num() == 0)
		{
			FKrtuworksError Error;
			Error.Code = TEXT("no_screenshot");
			Error.Message = TEXT("The engine gave no picture of the screen.");
			Self->Fail(Error);
			return;
		}
		Self->OnSuccess.Broadcast(Bytes);
		Self->SetReadyToDestroy();
	});
}

UKrtuworksReportBug* UKrtuworksReportBug::ReportBug(const UObject* WorldContextObject, const FString& Category, const FString& Description, const TArray<uint8>& Screenshot, const FString& Level)
{
	UKrtuworksReportBug* Node = NewObject<UKrtuworksReportBug>();
	Node->Category = Category;
	Node->Description = Description;
	Node->Screenshot = Screenshot;
	Node->Level = Level;
	Node->Attach(WorldContextObject);
	return Node;
}

void UKrtuworksReportBug::Activate()
{
	if (FailIfNotReady())
	{
		return;
	}
	krtu::BugReportInput Input;
	Input.category = ToStd(Category);
	Input.description = ToStd(Description);
	if (Screenshot.Num() > 0)
	{
		Input.screenshot = KrtuworksConvert::ToBytes(Screenshot);
	}
	if (!Level.IsEmpty())
	{
		Input.level = ToStd(Level);
	}
	TWeakObjectPtr<UKrtuworksReportBug> Self(this);
	Subsystem->Run<std::string>(
		[Input](krtu::Client& C) { return C.reportBug(Input); },
		[Self](const std::string& ReportId) {
			if (Self.IsValid())
			{
				Self->OnSuccess.Broadcast(ToFString(ReportId));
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

UKrtuworksMyBugReports* UKrtuworksMyBugReports::MyBugReports(const UObject* WorldContextObject)
{
	UKrtuworksMyBugReports* Node = NewObject<UKrtuworksMyBugReports>();
	Node->Attach(WorldContextObject);
	return Node;
}

void UKrtuworksMyBugReports::Activate()
{
	if (FailIfNotReady())
	{
		return;
	}
	TWeakObjectPtr<UKrtuworksMyBugReports> Self(this);
	Subsystem->Run<std::vector<krtu::BugReportView>>(
		[](krtu::Client& C) { return C.myBugReports(); },
		[Self](const std::vector<krtu::BugReportView>& Reports) {
			if (!Self.IsValid())
			{
				return;
			}
			TArray<FKrtuworksBugReport> Out;
			for (const krtu::BugReportView& Report : Reports)
			{
				Out.Add(KrtuworksConvert::ToBugReport(Report));
			}
			Self->OnSuccess.Broadcast(Out);
			Self->SetReadyToDestroy();
		},
		[Self](const FKrtuworksError& Error) {
			if (Self.IsValid())
			{
				Self->Fail(Error);
			}
		});
}
