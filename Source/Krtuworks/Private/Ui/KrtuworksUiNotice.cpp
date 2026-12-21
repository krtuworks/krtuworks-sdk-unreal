#include "KrtuworksUiNotice.h"

#include "KrtuworksUiViewport.h"

namespace
{
	/** The "Sent" line stays this long. */
	constexpr float NoticeSeconds = 4.0f;
}

void FKrtuworksNoticeLine::Open(const FString& Line)
{
	Close();
	if (!KrtuworksUiViewport::Exists())
	{
		return;
	}
	Notice = SNew(SKrtuworksNotice).Look(Look).Text(Line);
	KrtuworksUiViewport::Add(Notice.ToSharedRef(), KrtuworksUiViewport::CornerOrder);
	const std::weak_ptr<FKrtuworksNoticeLine> Weak = weak_from_this();
	const TSharedPtr<SKrtuworksNotice> Shown = Notice;
	Timer = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([Weak, Shown](float) {
		if (const std::shared_ptr<FKrtuworksNoticeLine> Self = Weak.lock())
		{
			if (Self->Notice == Shown)
			{
				Self->Close();
			}
		}
		return false;
	}), NoticeSeconds);
}

void FKrtuworksNoticeLine::Close()
{
	if (Notice.IsValid())
	{
		FTSTicker::GetCoreTicker().RemoveTicker(Timer);
		KrtuworksUiViewport::Remove(Notice.ToSharedRef());
		Notice.Reset();
	}
}
