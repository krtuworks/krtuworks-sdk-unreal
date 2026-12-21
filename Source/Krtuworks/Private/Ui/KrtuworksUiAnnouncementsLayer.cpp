#include "KrtuworksUiAnnouncementsLayer.h"

#include "Async/Async.h"
#include "KrtuworksUiInput.h"
#include "KrtuworksUiViewport.h"
#include "SKrtuworksAnnouncementInbox.h"
#include "SKrtuworksAnnouncementWindow.h"
#include "Ui/KrtuworksUiLook.h"

namespace
{
	/** The first page's picture is waited for this long; then the window opens without it. */
	constexpr float FirstPictureSeconds = 3.0f;
}

std::optional<krtu::AnnouncementAction> FKrtuworksAnnouncementsLayer::Ask(krtu::AnnouncementScreen Screen, bool bInbox, bool bStale)
{
	if (IsInGameThread())
	{
		UE_LOG(LogKrtuworks, Error, TEXT("Krtuworks: the announcements were asked for on the game thread; the screens are only for the SDK's own threads."));
		Screen.close();
		return std::nullopt;
	}
	const std::shared_ptr<FPendingAction> Pending = std::make_shared<FPendingAction>();
	const std::shared_ptr<krtu::AnnouncementScreen> Held = std::make_shared<krtu::AnnouncementScreen>(std::move(Screen));
	AsyncTask(ENamedThreads::GameThread, [Self = shared_from_this(), Held, Pending, bInbox, bStale]() { Self->Open(Held, Pending, bInbox, bStale); });
	while (!Pending->Wait(std::chrono::milliseconds(50)))
	{
	}
	return Pending->Get();
}

void FKrtuworksAnnouncementsLayer::Open(const std::shared_ptr<krtu::AnnouncementScreen>& Screen, const std::shared_ptr<FPendingAction>& Pending, bool bInbox, bool bStale)
{
	Close(std::nullopt);
	if (!KrtuworksUiViewport::Exists() || !Screen->isOpen())
	{
		UE_LOG(LogKrtuworks, Warning, TEXT("Krtuworks: no game viewport to show the announcements on."));
		Screen->close();
		Pending->Set(std::nullopt);
		return;
	}
	Waiting = Pending;
	if (bInbox)
	{
		OpenInbox(Screen, Pending, bStale);
		return;
	}
	OpenWindow(Screen, Pending);
}

void FKrtuworksAnnouncementsLayer::OpenInbox(const std::shared_ptr<krtu::AnnouncementScreen>& Screen, const std::shared_ptr<FPendingAction>& Pending, bool bStale)
{
	const TSharedRef<SKrtuworksAnnouncementInbox> Inbox = SNew(SKrtuworksAnnouncementInbox).Look(Look).Screen(Screen).Stale(bStale).OnEnded(EndedFor(Pending)).OnNotice(NoticeLine());
	Dispose = [Held = TWeakPtr<SKrtuworksAnnouncementInbox>(Inbox)]() {
		if (const TSharedPtr<SKrtuworksAnnouncementInbox> Pinned = Held.Pin())
		{
			Pinned->Dispose();
		}
	};
	ShowLayer(Inbox);
}

void FKrtuworksAnnouncementsLayer::OpenWindow(const std::shared_ptr<krtu::AnnouncementScreen>& Screen, const std::shared_ptr<FPendingAction>& Pending)
{
	const TSharedRef<SKrtuworksAnnouncementWindow> Window = SNew(SKrtuworksAnnouncementWindow).Look(Look).Screen(Screen).OnEnded(EndedFor(Pending)).OnNotice(NoticeLine());
	Dispose = [Held = TWeakPtr<SKrtuworksAnnouncementWindow>(Window)]() {
		if (const TSharedPtr<SKrtuworksAnnouncementWindow> Pinned = Held.Pin())
		{
			Pinned->Dispose();
		}
	};
	if (Window->FirstPictureSettled())
	{
		ShowLayer(Window);
		return;
	}
	// The first page waits for its picture; a picture that is not there in time is left out.
	const std::weak_ptr<FKrtuworksAnnouncementsLayer> Weak = weak_from_this();
	const std::shared_ptr<float> Waited = std::make_shared<float>(0.0f);
	Timer = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([Weak, Pending, Window, Waited](float DeltaTime) {
		const std::shared_ptr<FKrtuworksAnnouncementsLayer> Self = Weak.lock();
		if (!Self || Self->Waiting != Pending)
		{
			return false;
		}
		*Waited += DeltaTime;
		if (!Window->FirstPictureSettled())
		{
			if (*Waited < FirstPictureSeconds)
			{
				return true;
			}
			Window->GiveUpFirstPicture();
		}
		Self->ShowLayer(Window);
		return false;
	}), 0.05f);
}

FKrtuworksAnnouncementEnded FKrtuworksAnnouncementsLayer::EndedFor(const std::shared_ptr<FPendingAction>& Pending)
{
	const std::weak_ptr<FKrtuworksAnnouncementsLayer> Weak = weak_from_this();
	return FKrtuworksAnnouncementEnded::CreateLambda([Weak, Pending](const std::optional<krtu::AnnouncementAction>& Action) {
		// The widget ends itself from inside its own handler: the host removes it on the next turn.
		AsyncTask(ENamedThreads::GameThread, [Weak, Pending, Action]() {
			if (const std::shared_ptr<FKrtuworksAnnouncementsLayer> Self = Weak.lock())
			{
				if (Self->Waiting == Pending)
				{
					Self->Close(Action);
				}
			}
		});
	});
}

FKrtuworksAnnouncementNotice FKrtuworksAnnouncementsLayer::NoticeLine()
{
	const std::weak_ptr<FKrtuworksAnnouncementsLayer> Weak = weak_from_this();
	return FKrtuworksAnnouncementNotice::CreateLambda([Weak](const FString& Line) {
		AsyncTask(ENamedThreads::GameThread, [Weak, Line]() {
			if (const std::shared_ptr<FKrtuworksAnnouncementsLayer> Self = Weak.lock())
			{
				Self->Noticed(Line);
			}
		});
	});
}

void FKrtuworksAnnouncementsLayer::ShowLayer(const TSharedRef<SWidget>& Widget)
{
	if (!KrtuworksUiViewport::Exists())
	{
		Close(std::nullopt);
		return;
	}
	Layer = Widget;
	KrtuworksUiViewport::Add(Widget, KrtuworksUiViewport::ScreenOrder);
	Input->Take(this, Widget);
}

void FKrtuworksAnnouncementsLayer::Close(const std::optional<krtu::AnnouncementAction>& Action)
{
	FTSTicker::GetCoreTicker().RemoveTicker(Timer);
	Timer.Reset();
	if (Dispose)
	{
		Dispose();
		Dispose = nullptr;
	}
	if (Layer.IsValid())
	{
		KrtuworksUiViewport::Remove(Layer.ToSharedRef());
		Layer.Reset();
		Input->Release(this);
	}
	if (Waiting)
	{
		Waiting->Set(Action);
		Waiting.reset();
	}
}
