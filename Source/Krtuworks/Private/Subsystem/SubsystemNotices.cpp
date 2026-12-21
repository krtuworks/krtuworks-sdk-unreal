#include "Subsystem/SubsystemNotices.h"

#include "Async/Async.h"
#include "KrtuworksConvert.h"
#include "KrtuworksHandOff.h"
#include "Subsystem/SubsystemTurns.h"
#include "Ui/KrtuworksUiHost.h"
#include "Ui/KrtuworksUiLook.h"

#include <chrono>

using KrtuworksConvert::ToFString;
using KrtuworksSubsystemParts::NoticeTurn;
using KrtuworksSubsystemParts::StillPlays;

namespace
{
	/** A fixed bug waits this long to reach the game thread; past it, it is told on the next look instead. */
	constexpr auto FixHandOffWait = std::chrono::milliseconds(5000);

	void InstallIdentity(UKrtuworksSubsystem& Subsystem, const std::shared_ptr<krtu::Client>& Client)
	{
		TWeakObjectPtr<UKrtuworksSubsystem> Self(&Subsystem);
		Client->setIdentityChangedHandler([Self](const krtu::IdentityChange& Change) {
			AsyncTask(ENamedThreads::GameThread, [Self, Converted = KrtuworksConvert::ToChange(Change)]() {
				if (Self.IsValid())
				{
					Self->OnIdentityChanged.Broadcast(Converted);
				}
			});
		});
		Client->setMergeSettledHandler([Self](const krtu::MergeSettlement& Settled) {
			AsyncTask(ENamedThreads::GameThread, [Self, Previous = ToFString(Settled.previousSubject), Waiting = static_cast<int32>(Settled.waitingSaves.size())]() {
				if (Self.IsValid())
				{
					Self->OnMergeSettled.Broadcast(Previous, Waiting);
				}
			});
		});
	}

	void InstallReminder(UKrtuworksSubsystem& Subsystem, const std::shared_ptr<krtu::Client>& Client, const std::shared_ptr<FKrtuworksUiSlot>& Slot)
	{
		TWeakObjectPtr<UKrtuworksSubsystem> Self(&Subsystem);
		const std::weak_ptr<krtu::Client> Weak = Client;
		Client->setLinkReminderHandler([Self, Slot, Weak](const std::string& Reason) {
			const std::optional<krtu::PlayerTurn> Turn = NoticeTurn(Weak);
			if (!Turn)
			{
				return;
			}
			AsyncTask(ENamedThreads::GameThread, [Self, Weak, Owner = *Turn, Converted = ToFString(Reason)]() {
				if (Self.IsValid() && StillPlays(Weak, Owner))
				{
					Self->OnLinkReminder.Broadcast(Converted);
				}
			});
			// The ready-made corner prompt waits for the player's answer: not on the SDK's thread.
			Async(EAsyncExecution::Thread, [Slot]() {
				if (const std::shared_ptr<krtu::UiController> Ui = Slot->Get())
				{
					Ui->remind();
				}
			});
		});
	}

	void InstallFixes(UKrtuworksSubsystem& Subsystem, const std::shared_ptr<krtu::Client>& Client)
	{
		TWeakObjectPtr<UKrtuworksSubsystem> Self(&Subsystem);
		const std::weak_ptr<krtu::Client> Weak = Client;
		// A fix counts as told only once OnBugFixed has it, on the game thread, with its player still playing.
		Client->setBugFixedReceiver([Self, Weak](const krtu::BugReportView& Report) {
			const std::optional<krtu::PlayerTurn> Turn = NoticeTurn(Weak);
			if (!Turn)
			{
				return false;
			}
			const FKrtuworksBugReport Converted = KrtuworksConvert::ToBugReport(Report);
			const auto Tell = [Self, Weak, Owner = *Turn, Converted]() {
				const bool bTold = Self.IsValid() && Self->OnBugFixed.IsBound() && StillPlays(Weak, Owner);
				if (bTold)
				{
					Self->OnBugFixed.Broadcast(Converted);
				}
				return bTold;
			};
			if (IsInGameThread())
			{
				return Tell();
			}
			return KrtuworksHandOff::Wait([](std::function<void()> Run) { AsyncTask(ENamedThreads::GameThread, [Run = MoveTemp(Run)]() { Run(); }); }, Tell, FixHandOffWait);
		});
		// A late crash is the last launch's, not the current player's: it goes to the game thread whoever plays by then.
		Client->setCrashedLateHandler([Self](const krtu::CrashedLastTime& Crash) {
			AsyncTask(ENamedThreads::GameThread, [Self, Converted = KrtuworksConvert::ToCrashedLastTime(Crash)]() {
				if (Self.IsValid())
				{
					Self->OnCrashedLate.Broadcast(Converted);
				}
			});
		});
		// Same hand-off as a fixed bug: told once it has reached the game thread with its player still playing.
		Client->setCrashFixedReceiver([Self, Weak](const krtu::CrashIssueView& Issue) {
			const std::optional<krtu::PlayerTurn> Turn = NoticeTurn(Weak);
			if (!Turn)
			{
				return false;
			}
			const FKrtuworksCrashIssue Converted = KrtuworksConvert::ToCrashIssue(Issue);
			const auto Tell = [Self, Weak, Owner = *Turn, Converted]() {
				const bool bTold = Self.IsValid() && Self->OnCrashFixed.IsBound() && StillPlays(Weak, Owner);
				if (bTold)
				{
					Self->OnCrashFixed.Broadcast(Converted);
				}
				return bTold;
			};
			if (IsInGameThread())
			{
				return Tell();
			}
			return KrtuworksHandOff::Wait([](std::function<void()> Run) { AsyncTask(ENamedThreads::GameThread, [Run = MoveTemp(Run)]() { Run(); }); }, Tell, FixHandOffWait);
		});
	}

	void InstallPlatform(UKrtuworksSubsystem& Subsystem, const std::shared_ptr<krtu::Client>& Client, const std::shared_ptr<FKrtuworksUiSlot>& Slot)
	{
		TWeakObjectPtr<UKrtuworksSubsystem> Self(&Subsystem);
		const std::weak_ptr<krtu::Client> Weak = Client;
		Client->setPlatformLinkNoticeHandler([Self, Weak](const krtu::PlatformLink& Link) {
			const std::optional<krtu::PlayerTurn> Turn = NoticeTurn(Weak);
			if (!Turn)
			{
				return;
			}
			AsyncTask(ENamedThreads::GameThread, [Self, Weak, Owner = *Turn, AccountId = ToFString(Link.platformAccountId), State = ToFString(Link.state)]() {
				if (Self.IsValid() && StillPlays(Weak, Owner))
				{
					Self->OnPlatformLinkNotice.Broadcast(AccountId, State);
				}
			});
		});
		Client->setPlatformSaveConflictHandler([Self, Slot, Weak](const krtu::PlatformSaveConflict& Conflict) {
			const std::optional<krtu::PlayerTurn> Turn = NoticeTurn(Weak);
			if (!Turn)
			{
				return;
			}
			AsyncTask(ENamedThreads::GameThread, [Self, Weak, Owner = *Turn, Converted = KrtuworksConvert::ToPlatformSaveConflict(Conflict)]() {
				if (Self.IsValid() && StillPlays(Weak, Owner))
				{
					Self->OnPlatformSaveConflict.Broadcast(Converted);
				}
			});
			Async(EAsyncExecution::Thread, [Slot, Conflict]() {
				if (const std::shared_ptr<krtu::UiController> Ui = Slot->Get())
				{
					// Nobody waits on this thread: an error escaping it would end the game.
					try
					{
						Ui->resolvePlatformSaveConflict(Conflict);
					}
					catch (const std::exception& Err)
					{
						UE_LOG(LogKrtuworks, Warning, TEXT("Krtuworks SDK: the Steam Cloud save choice did not go through: %s"), UTF8_TO_TCHAR(Err.what()));
					}
				}
			});
		});
	}
}

namespace KrtuworksSubsystemParts
{
	void InstallNotices(UKrtuworksSubsystem& Subsystem, const std::shared_ptr<krtu::Client>& Client, const std::shared_ptr<FKrtuworksUiSlot>& Slot)
	{
		InstallIdentity(Subsystem, Client);
		InstallReminder(Subsystem, Client, Slot);
		InstallFixes(Subsystem, Client);
		InstallPlatform(Subsystem, Client, Slot);
	}
}
