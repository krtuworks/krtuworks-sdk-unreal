#include "KrtuworksUiHost.h"

#include "Async/Async.h"
#include "Containers/Ticker.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/PlayerController.h"
#include "KrtuworksConvert.h"
#include "SKrtuworksAccount.h"
#include "SKrtuworksAnnouncements.h"
#include "SKrtuworksScreen.h"
#include "Ui/KrtuworksUiLook.h"

#include <chrono>
#include <functional>
#include <future>
#include <mutex>
#include <optional>

namespace
{
	/** Above the game's own widgets. */
	constexpr int32 ScreenOrder = 20000;
	constexpr int32 ReminderOrder = 19000;
	/** A reminder nobody answers means "later". */
	constexpr float ReminderSeconds = 20.0f;
	/** The "Sent" line stays this long. */
	constexpr float NoticeSeconds = 4.0f;

	/** One question waiting for its answer: set once, by whoever comes first. */
	template <class TAnswer>
	class TPending
	{
	public:
		TPending() : Future(Promise.get_future()) {}

		void Set(const TAnswer& Answer)
		{
			std::lock_guard<std::mutex> Lock(Mutex);
			if (!bSet)
			{
				bSet = true;
				Promise.set_value(Answer);
			}
		}

		/** True once the answer is there. */
		bool Wait(std::chrono::milliseconds Duration) { return Future.wait_for(Duration) == std::future_status::ready; }

		TAnswer Get() { return Future.get(); }

	private:
		std::mutex Mutex;
		bool bSet = false;
		std::promise<TAnswer> Promise;
		std::future<TAnswer> Future;
	};

	using FPendingAnswer = TPending<krtu::UiAnswer>;
	using FPendingReminder = TPending<krtu::UiReminderAnswer>;
	using FPendingCrash = TPending<krtu::UiCrashAnswer>;
	using FPendingAction = TPending<std::optional<krtu::AnnouncementAction>>;

	/** The first page's picture is waited for this long; then the window opens without it. */
	constexpr float FirstPictureSeconds = 3.0f;

	class FSlateUiHost final : public IKrtuworksUiHost, public std::enable_shared_from_this<FSlateUiHost>
	{
	public:
		explicit FSlateUiHost(std::shared_ptr<FKrtuworksUiLook> InLook) : Look(std::move(InLook)) {}

		krtu::UiAnswer show(const krtu::UiScreen& Screen, const krtu::CancelToken& Dismiss) override
		{
			if (IsInGameThread())
			{
				UE_LOG(LogKrtuworks, Error, TEXT("Krtuworks: a ready-made screen was asked for on the game thread; the screens are only for the SDK's own threads."));
				return krtu::UiAnswer();
			}
			const std::shared_ptr<FPendingAnswer> Pending = std::make_shared<FPendingAnswer>();
			AsyncTask(ENamedThreads::GameThread, [Self = shared_from_this(), Screen, Pending]() { Self->Open(Screen, Pending); });
			while (!Pending->Wait(std::chrono::milliseconds(50)))
			{
				if (Dismiss.cancelled())
				{
					Pending->Set(krtu::UiAnswer());
				}
			}
			return Pending->Get();
		}

		void update(const krtu::UiScreen& Screen) override
		{
			AsyncTask(ENamedThreads::GameThread, [Self = shared_from_this(), Screen]() {
				if (Self->Overlay.IsValid())
				{
					Self->Overlay->SetScreen(Screen);
					Self->FocusOverlay();
				}
			});
		}

		void close() override
		{
			AsyncTask(ENamedThreads::GameThread, [Self = shared_from_this()]() { Self->RemoveOverlay(); });
		}

		krtu::UiReminderAnswer remind() override
		{
			if (IsInGameThread())
			{
				return krtu::UiReminderAnswer::Later;
			}
			const std::shared_ptr<FPendingReminder> Pending = std::make_shared<FPendingReminder>();
			AsyncTask(ENamedThreads::GameThread, [Self = shared_from_this(), Pending]() { Self->OpenReminder(Pending); });
			return Pending->Get();
		}

		bool asksAfterCrash() const override { return true; }

		krtu::UiCrashAnswer askCrash() override
		{
			if (IsInGameThread())
			{
				return krtu::UiCrashAnswer::Later;
			}
			const std::shared_ptr<FPendingCrash> Pending = std::make_shared<FPendingCrash>();
			AsyncTask(ENamedThreads::GameThread, [Self = shared_from_this(), Pending]() { Self->OpenCrashCorner(Pending); });
			return Pending->Get();
		}

		bool drawsAnnouncements() const override { return true; }

		std::optional<krtu::AnnouncementAction> announcements(krtu::AnnouncementScreen Screen) override { return AskAnnouncements(std::move(Screen), false, false); }

		std::optional<krtu::AnnouncementAction> announcementInbox(krtu::AnnouncementScreen Screen, bool Stale) override { return AskAnnouncements(std::move(Screen), true, Stale); }

		void notice(const std::string& Text) override
		{
			AsyncTask(ENamedThreads::GameThread, [Self = shared_from_this(), Line = KrtuworksConvert::ToFString(Text)]() { Self->OpenNotice(Line); });
		}

		void Shutdown() override
		{
			RemoveOverlay();
			CloseAnnouncements(std::nullopt);
			CloseReminder(krtu::UiReminderAnswer::Later);
			CloseCrashCorner(krtu::UiCrashAnswer::Later);
			CloseNotice();
			if (Waiting)
			{
				Waiting->Set(krtu::UiAnswer());
				Waiting.reset();
			}
		}

	private:
		/** Game thread: puts `Screen` up, or replaces what the open screen of its kind shows. */
		void Open(const krtu::UiScreen& Screen, const std::shared_ptr<FPendingAnswer>& Pending)
		{
			if (Waiting && Waiting != Pending)
			{
				Waiting->Set(krtu::UiAnswer());
			}
			Waiting = Pending;
			if (GEngine == nullptr || GEngine->GameViewport == nullptr)
			{
				UE_LOG(LogKrtuworks, Warning, TEXT("Krtuworks: no game viewport to show a screen on."));
				Pending->Set(krtu::UiAnswer());
				return;
			}
			if (Overlay.IsValid() && OverlayKind == Screen.kind)
			{
				Overlay->SetScreen(Screen);
				FocusOverlay();
				return;
			}
			RemoveOverlay();
			OverlayKind = Screen.kind;
			std::weak_ptr<FSlateUiHost> Weak = weak_from_this();
			Overlay = SNew(SKrtuworksScreen).Look(Look).Screen(Screen).OnAnswer(FKrtuworksScreenAnswer::CreateLambda([Weak](const krtu::UiAnswer& Answer) {
				if (const std::shared_ptr<FSlateUiHost> Self = Weak.lock())
				{
					// The question being asked now; once answered, a second press before the controller closes the screen is not another answer.
					if (Self->Waiting)
					{
						Self->Waiting->Set(Answer);
					}
				}
			}));
			GEngine->GameViewport->AddViewportWidgetContent(Overlay.ToSharedRef(), ScreenOrder);
			TakeInput();
		}

		/** Game thread: the screen has the keyboard and the gamepad (and the cursor) until it closes. */
		void TakeInput()
		{
			TakeInputFor(FocusTarget());
		}

		/** Game thread: `Target` has the keyboard and the gamepad (and the cursor) until ReleaseInput(). */
		void TakeInputFor(const TSharedPtr<SWidget>& Target)
		{
			if (UWorld* World = GEngine->GameViewport->GetWorld())
			{
				if (APlayerController* Controller = GEngine->GetFirstLocalPlayerController(World))
				{
					Player = Controller;
					bCursorBefore = Controller->bShowMouseCursor;
					Controller->SetShowMouseCursor(true);
					FInputModeUIOnly Mode;
					Mode.SetWidgetToFocus(Target);
					Controller->SetInputMode(Mode);
				}
			}
			FocusWidget(Target);
		}

		TSharedPtr<SWidget> FocusTarget() const
		{
			return Overlay->GetInitialFocus().IsValid() ? Overlay->GetInitialFocus() : TSharedPtr<SWidget>(Overlay);
		}

		void FocusOverlay()
		{
			if (Overlay.IsValid())
			{
				FocusWidget(FocusTarget());
			}
		}

		/** Game thread: focus goes to `Target`, now and again once the widget has joined the window's layout on the next frame. */
		void FocusWidget(const TSharedPtr<SWidget>& Target)
		{
			if (!Target.IsValid() || !FSlateApplication::IsInitialized())
			{
				return;
			}
			FSlateApplication::Get().SetUserFocus(0, Target, EFocusCause::SetDirectly);
			const TWeakPtr<SWidget> WeakTarget = Target;
			FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([WeakTarget](float) {
				if (const TSharedPtr<SWidget> Held = WeakTarget.Pin())
				{
					if (FSlateApplication::IsInitialized())
					{
						FSlateApplication::Get().SetUserFocus(0, Held, EFocusCause::SetDirectly);
					}
				}
				return false;
			}));
		}

		void RemoveOverlay()
		{
			if (!Overlay.IsValid())
			{
				return;
			}
			if (GEngine != nullptr && GEngine->GameViewport != nullptr)
			{
				GEngine->GameViewport->RemoveViewportWidgetContent(Overlay.ToSharedRef());
			}
			Overlay.Reset();
			ReleaseInput();
		}

		void ReleaseInput()
		{
			if (APlayerController* Controller = Player.Get())
			{
				Controller->SetShowMouseCursor(bCursorBefore);
				Controller->SetInputMode(FInputModeGameOnly());
			}
			Player.Reset();
			if (FSlateApplication::IsInitialized())
			{
				FSlateApplication::Get().SetAllUserFocusToGameViewport();
			}
		}

		/** An SDK thread asks for the window or the section: the call blocks until the player closes it. */
		std::optional<krtu::AnnouncementAction> AskAnnouncements(krtu::AnnouncementScreen Screen, bool bInbox, bool bStale)
		{
			if (IsInGameThread())
			{
				UE_LOG(LogKrtuworks, Error, TEXT("Krtuworks: the announcements were asked for on the game thread; the screens are only for the SDK's own threads."));
				Screen.close();
				return std::nullopt;
			}
			const std::shared_ptr<FPendingAction> Pending = std::make_shared<FPendingAction>();
			const std::shared_ptr<krtu::AnnouncementScreen> Held = std::make_shared<krtu::AnnouncementScreen>(std::move(Screen));
			AsyncTask(ENamedThreads::GameThread, [Self = shared_from_this(), Held, Pending, bInbox, bStale]() { Self->OpenAnnouncements(Held, Pending, bInbox, bStale); });
			while (!Pending->Wait(std::chrono::milliseconds(50)))
			{
			}
			return Pending->Get();
		}

		/** Game thread: puts the window (after its first picture, at most FirstPictureSeconds) or the section up. */
		void OpenAnnouncements(const std::shared_ptr<krtu::AnnouncementScreen>& Screen, const std::shared_ptr<FPendingAction>& Pending, bool bInbox, bool bStale)
		{
			CloseAnnouncements(std::nullopt);
			if (GEngine == nullptr || GEngine->GameViewport == nullptr || !Screen->isOpen())
			{
				UE_LOG(LogKrtuworks, Warning, TEXT("Krtuworks: no game viewport to show the announcements on."));
				Screen->close();
				Pending->Set(std::nullopt);
				return;
			}
			AnnouncementsWaiting = Pending;
			const std::weak_ptr<FSlateUiHost> Weak = weak_from_this();
			const auto Ended = FKrtuworksAnnouncementEnded::CreateLambda([Weak, Pending](const std::optional<krtu::AnnouncementAction>& Action) {
				// The widget ends itself from inside its own handler: the host removes it on the next turn.
				AsyncTask(ENamedThreads::GameThread, [Weak, Pending, Action]() {
					if (const std::shared_ptr<FSlateUiHost> Self = Weak.lock())
					{
						if (Self->AnnouncementsWaiting == Pending)
						{
							Self->CloseAnnouncements(Action);
						}
					}
				});
			});
			const auto Noticed = FKrtuworksAnnouncementNotice::CreateLambda([Weak](const FString& Line) {
				AsyncTask(ENamedThreads::GameThread, [Weak, Line]() {
					if (const std::shared_ptr<FSlateUiHost> Self = Weak.lock())
					{
						Self->OpenNotice(Line);
					}
				});
			});
			if (bInbox)
			{
				const TSharedRef<SKrtuworksAnnouncementInbox> Inbox = SNew(SKrtuworksAnnouncementInbox).Look(Look).Screen(Screen).Stale(bStale).OnEnded(Ended).OnNotice(Noticed);
				AnnouncementsDispose = [Held = TWeakPtr<SKrtuworksAnnouncementInbox>(Inbox)]() {
					if (const TSharedPtr<SKrtuworksAnnouncementInbox> Pinned = Held.Pin())
					{
						Pinned->Dispose();
					}
				};
				ShowAnnouncementsLayer(Inbox);
				return;
			}
			const TSharedRef<SKrtuworksAnnouncementWindow> Window = SNew(SKrtuworksAnnouncementWindow).Look(Look).Screen(Screen).OnEnded(Ended).OnNotice(Noticed);
			AnnouncementsDispose = [Held = TWeakPtr<SKrtuworksAnnouncementWindow>(Window)]() {
				if (const TSharedPtr<SKrtuworksAnnouncementWindow> Pinned = Held.Pin())
				{
					Pinned->Dispose();
				}
			};
			if (Window->FirstPictureSettled())
			{
				ShowAnnouncementsLayer(Window);
				return;
			}
			// The first page waits for its picture; a picture that is not there in time is left out.
			const std::shared_ptr<float> Waited = std::make_shared<float>(0.0f);
			AnnouncementsTimer = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([Weak, Pending, Window, Waited](float DeltaTime) {
				const std::shared_ptr<FSlateUiHost> Self = Weak.lock();
				if (!Self || Self->AnnouncementsWaiting != Pending)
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
				Self->ShowAnnouncementsLayer(Window);
				return false;
			}), 0.05f);
		}

		void ShowAnnouncementsLayer(const TSharedRef<SWidget>& Widget)
		{
			if (GEngine == nullptr || GEngine->GameViewport == nullptr)
			{
				CloseAnnouncements(std::nullopt);
				return;
			}
			AnnouncementsLayer = Widget;
			GEngine->GameViewport->AddViewportWidgetContent(Widget, ScreenOrder);
			TakeInputFor(Widget);
		}

		/** Game thread: takes the window or the section down and answers the waiting call. */
		void CloseAnnouncements(const std::optional<krtu::AnnouncementAction>& Action)
		{
			FTSTicker::GetCoreTicker().RemoveTicker(AnnouncementsTimer);
			AnnouncementsTimer.Reset();
			if (AnnouncementsDispose)
			{
				AnnouncementsDispose();
				AnnouncementsDispose = nullptr;
			}
			if (AnnouncementsLayer.IsValid())
			{
				if (GEngine != nullptr && GEngine->GameViewport != nullptr)
				{
					GEngine->GameViewport->RemoveViewportWidgetContent(AnnouncementsLayer.ToSharedRef());
				}
				AnnouncementsLayer.Reset();
				ReleaseInput();
			}
			if (AnnouncementsWaiting)
			{
				AnnouncementsWaiting->Set(Action);
				AnnouncementsWaiting.reset();
			}
		}

		void OpenReminder(const std::shared_ptr<FPendingReminder>& Pending)
		{
			CloseReminder(krtu::UiReminderAnswer::Later);
			if (GEngine == nullptr || GEngine->GameViewport == nullptr)
			{
				Pending->Set(krtu::UiReminderAnswer::Later);
				return;
			}
			Reminding = Pending;
			const std::weak_ptr<FSlateUiHost> Weak = weak_from_this();
			Reminder = SNew(SKrtuworksReminder)
						   .Look(Look)
						   .OnLink(FKrtuworksChosen::CreateLambda([Weak]() { AnswerReminder(Weak, krtu::UiReminderAnswer::Link); }))
						   .OnLater(FKrtuworksChosen::CreateLambda([Weak]() { AnswerReminder(Weak, krtu::UiReminderAnswer::Later); }));
			GEngine->GameViewport->AddViewportWidgetContent(Reminder.ToSharedRef(), ReminderOrder);
			ReminderTimer = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([Weak, Pending](float) {
				if (const std::shared_ptr<FSlateUiHost> Self = Weak.lock())
				{
					if (Self->Reminding == Pending)
					{
						Self->CloseReminder(krtu::UiReminderAnswer::Later);
					}
				}
				return false;
			}), ReminderSeconds);
		}

		/** The prompt's button was pressed: it closes on the next turn, not while the button is still handling the press. */
		static void AnswerReminder(const std::weak_ptr<FSlateUiHost>& Weak, krtu::UiReminderAnswer Answer)
		{
			AsyncTask(ENamedThreads::GameThread, [Weak, Answer]() {
				if (const std::shared_ptr<FSlateUiHost> Self = Weak.lock())
				{
					Self->CloseReminder(Answer);
				}
			});
		}

		void CloseReminder(krtu::UiReminderAnswer Answer)
		{
			if (Reminder.IsValid() && GEngine != nullptr && GEngine->GameViewport != nullptr)
			{
				GEngine->GameViewport->RemoveViewportWidgetContent(Reminder.ToSharedRef());
			}
			Reminder.Reset();
			if (Reminding)
			{
				FTSTicker::GetCoreTicker().RemoveTicker(ReminderTimer);
				Reminding->Set(Answer);
				Reminding.reset();
			}
		}

		/** Game thread: the "game closed unexpectedly" prompt in the corner, like the link reminder, for ReminderSeconds. */
		void OpenCrashCorner(const std::shared_ptr<FPendingCrash>& Pending)
		{
			CloseCrashCorner(krtu::UiCrashAnswer::Later);
			if (GEngine == nullptr || GEngine->GameViewport == nullptr)
			{
				Pending->Set(krtu::UiCrashAnswer::Later);
				return;
			}
			CrashAsking = Pending;
			const std::weak_ptr<FSlateUiHost> Weak = weak_from_this();
			CrashCorner = SNew(SKrtuworksReminder)
							  .Look(Look)
							  .Title(Look->Text("crashPrompt.title"))
							  .Body(Look->Text("crashPrompt.body"))
							  .LaterLabel(Look->Text("crashPrompt.later"))
							  .AcceptLabel(Look->Text("crashPrompt.tell"))
							  .OnLink(FKrtuworksChosen::CreateLambda([Weak]() { AnswerCrashCorner(Weak, krtu::UiCrashAnswer::Tell); }))
							  .OnLater(FKrtuworksChosen::CreateLambda([Weak]() { AnswerCrashCorner(Weak, krtu::UiCrashAnswer::Later); }));
			GEngine->GameViewport->AddViewportWidgetContent(CrashCorner.ToSharedRef(), ReminderOrder);
			CrashTimer = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([Weak, Pending](float) {
				if (const std::shared_ptr<FSlateUiHost> Self = Weak.lock())
				{
					if (Self->CrashAsking == Pending)
					{
						Self->CloseCrashCorner(krtu::UiCrashAnswer::Later);
					}
				}
				return false;
			}), ReminderSeconds);
		}

		static void AnswerCrashCorner(const std::weak_ptr<FSlateUiHost>& Weak, krtu::UiCrashAnswer Answer)
		{
			AsyncTask(ENamedThreads::GameThread, [Weak, Answer]() {
				if (const std::shared_ptr<FSlateUiHost> Self = Weak.lock())
				{
					Self->CloseCrashCorner(Answer);
				}
			});
		}

		void CloseCrashCorner(krtu::UiCrashAnswer Answer)
		{
			if (CrashCorner.IsValid() && GEngine != nullptr && GEngine->GameViewport != nullptr)
			{
				GEngine->GameViewport->RemoveViewportWidgetContent(CrashCorner.ToSharedRef());
			}
			CrashCorner.Reset();
			if (CrashAsking)
			{
				FTSTicker::GetCoreTicker().RemoveTicker(CrashTimer);
				CrashAsking->Set(Answer);
				CrashAsking.reset();
			}
		}

		/** Game thread: a line in the corner that goes away by itself. */
		void OpenNotice(const FString& Line)
		{
			CloseNotice();
			if (GEngine == nullptr || GEngine->GameViewport == nullptr)
			{
				return;
			}
			Notice = SNew(SKrtuworksNotice).Look(Look).Text(Line);
			GEngine->GameViewport->AddViewportWidgetContent(Notice.ToSharedRef(), ReminderOrder);
			const std::weak_ptr<FSlateUiHost> Weak = weak_from_this();
			const TSharedPtr<SKrtuworksNotice> Shown = Notice;
			NoticeTimer = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([Weak, Shown](float) {
				if (const std::shared_ptr<FSlateUiHost> Self = Weak.lock())
				{
					if (Self->Notice == Shown)
					{
						Self->CloseNotice();
					}
				}
				return false;
			}), NoticeSeconds);
		}

		void CloseNotice()
		{
			if (Notice.IsValid())
			{
				FTSTicker::GetCoreTicker().RemoveTicker(NoticeTimer);
				if (GEngine != nullptr && GEngine->GameViewport != nullptr)
				{
					GEngine->GameViewport->RemoveViewportWidgetContent(Notice.ToSharedRef());
				}
				Notice.Reset();
			}
		}

		std::shared_ptr<FKrtuworksUiLook> Look;
		// Game thread only, from here on.
		TSharedPtr<SKrtuworksScreen> Overlay;
		TSharedPtr<SWidget> AnnouncementsLayer;
		std::shared_ptr<FPendingAction> AnnouncementsWaiting;
		std::function<void()> AnnouncementsDispose;
		FTSTicker::FDelegateHandle AnnouncementsTimer;
		krtu::UiScreenKind OverlayKind = krtu::UiScreenKind::Error;
		std::shared_ptr<FPendingAnswer> Waiting;
		TWeakObjectPtr<APlayerController> Player;
		bool bCursorBefore = false;
		TSharedPtr<SKrtuworksReminder> Reminder;
		std::shared_ptr<FPendingReminder> Reminding;
		FTSTicker::FDelegateHandle ReminderTimer;
		TSharedPtr<SKrtuworksReminder> CrashCorner;
		std::shared_ptr<FPendingCrash> CrashAsking;
		FTSTicker::FDelegateHandle CrashTimer;
		TSharedPtr<SKrtuworksNotice> Notice;
		FTSTicker::FDelegateHandle NoticeTimer;
	};
}

namespace KrtuworksUi
{
	std::shared_ptr<IKrtuworksUiHost> MakeSlateHost(std::shared_ptr<FKrtuworksUiLook> Look)
	{
		return std::make_shared<FSlateUiHost>(std::move(Look));
	}
}
