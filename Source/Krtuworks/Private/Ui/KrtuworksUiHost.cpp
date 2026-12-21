#include "KrtuworksUiHost.h"

#include "Async/Async.h"
#include "KrtuworksConvert.h"
#include "KrtuworksUiAnnouncementsLayer.h"
#include "KrtuworksUiCorner.h"
#include "KrtuworksUiInput.h"
#include "KrtuworksUiNotice.h"
#include "KrtuworksUiScreenLayer.h"
#include "Ui/KrtuworksUiLook.h"

#include <chrono>
#include <memory>
#include <optional>

namespace
{
	/** A reminder nobody answers means "later". */
	constexpr float ReminderSeconds = 20.0f;

	using FReminderCorner = TKrtuworksCorner<krtu::UiReminderAnswer>;
	using FCrashCorner = TKrtuworksCorner<krtu::UiCrashAnswer>;

	std::shared_ptr<FReminderCorner> MakeReminderCorner(const std::shared_ptr<FKrtuworksUiLook>& Look)
	{
		return std::make_shared<FReminderCorner>(krtu::UiReminderAnswer::Link, krtu::UiReminderAnswer::Later, ReminderSeconds, [Look](FKrtuworksChosen Link, FKrtuworksChosen Later) {
			return StaticCastSharedRef<SWidget>(SNew(SKrtuworksReminder).Look(Look).OnLink(Link).OnLater(Later));
		});
	}

	std::shared_ptr<FCrashCorner> MakeCrashCorner(const std::shared_ptr<FKrtuworksUiLook>& Look)
	{
		return std::make_shared<FCrashCorner>(krtu::UiCrashAnswer::Tell, krtu::UiCrashAnswer::Later, ReminderSeconds, [Look](FKrtuworksChosen Tell, FKrtuworksChosen Later) {
			return StaticCastSharedRef<SWidget>(SNew(SKrtuworksReminder)
							.Look(Look)
							.Title(Look->Text("crashPrompt.title"))
							.Body(Look->Text("crashPrompt.body"))
							.LaterLabel(Look->Text("crashPrompt.later"))
							.AcceptLabel(Look->Text("crashPrompt.tell"))
							.OnLink(Tell)
							.OnLater(Later));
		});
	}

	/** The host asks the SDK thread's question on the game thread and waits there for its answer; each part draws one of the screens. */
	class FSlateUiHost final : public IKrtuworksUiHost
	{
	public:
		explicit FSlateUiHost(std::shared_ptr<FKrtuworksUiLook> InLook)
			: Input(std::make_shared<FKrtuworksUiInput>(InLook))
			, Screens(std::make_shared<FKrtuworksScreenLayer>(InLook, Input))
			, Notice(std::make_shared<FKrtuworksNoticeLine>(InLook))
			, Announcements(std::make_shared<FKrtuworksAnnouncementsLayer>(InLook, Input, [Line = Notice](const FString& Text) { Line->Open(Text); }))
			, Reminder(MakeReminderCorner(InLook))
			, CrashCorner(MakeCrashCorner(InLook))
		{
		}

		krtu::UiAnswer show(const krtu::UiScreen& Screen, const krtu::CancelToken& Dismiss) override
		{
			if (IsInGameThread())
			{
				UE_LOG(LogKrtuworks, Error, TEXT("Krtuworks: a ready-made screen was asked for on the game thread; the screens are only for the SDK's own threads."));
				return krtu::UiAnswer();
			}
			const std::shared_ptr<FPendingAnswer> Pending = std::make_shared<FPendingAnswer>();
			AsyncTask(ENamedThreads::GameThread, [Layer = Screens, Screen, Pending]() { Layer->Open(Screen, Pending); });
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
			AsyncTask(ENamedThreads::GameThread, [Layer = Screens, Screen]() { Layer->Update(Screen); });
		}

		void close() override
		{
			AsyncTask(ENamedThreads::GameThread, [Layer = Screens]() { Layer->Remove(); });
		}

		krtu::UiReminderAnswer remind() override
		{
			if (IsInGameThread())
			{
				return krtu::UiReminderAnswer::Later;
			}
			const std::shared_ptr<FPendingReminder> Pending = std::make_shared<FPendingReminder>();
			AsyncTask(ENamedThreads::GameThread, [Corner = Reminder, Pending]() { Corner->Open(Pending); });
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
			AsyncTask(ENamedThreads::GameThread, [Corner = CrashCorner, Pending]() { Corner->Open(Pending); });
			return Pending->Get();
		}

		bool drawsAnnouncements() const override { return true; }

		std::optional<krtu::AnnouncementAction> announcements(krtu::AnnouncementScreen Screen) override { return Announcements->Ask(std::move(Screen), false, false); }

		std::optional<krtu::AnnouncementAction> announcementInbox(krtu::AnnouncementScreen Screen, bool Stale) override { return Announcements->Ask(std::move(Screen), true, Stale); }

		void notice(const std::string& Text) override
		{
			AsyncTask(ENamedThreads::GameThread, [Line = Notice, Text = KrtuworksConvert::ToFString(Text)]() { Line->Open(Text); });
		}

		void Shutdown() override
		{
			Screens->Remove();
			Announcements->Close(std::nullopt);
			Reminder->Close(krtu::UiReminderAnswer::Later);
			CrashCorner->Close(krtu::UiCrashAnswer::Later);
			Notice->Close();
			Screens->DismissWaiting();
		}

	private:
		const std::shared_ptr<FKrtuworksUiInput> Input;
		const std::shared_ptr<FKrtuworksScreenLayer> Screens;
		const std::shared_ptr<FKrtuworksNoticeLine> Notice;
		const std::shared_ptr<FKrtuworksAnnouncementsLayer> Announcements;
		const std::shared_ptr<FReminderCorner> Reminder;
		const std::shared_ptr<FCrashCorner> CrashCorner;
	};
}

namespace KrtuworksUi
{
	std::shared_ptr<IKrtuworksUiHost> MakeSlateHost(std::shared_ptr<FKrtuworksUiLook> Look)
	{
		return std::make_shared<FSlateUiHost>(std::move(Look));
	}
}
