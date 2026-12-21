#include "KrtuworksAnnouncementSession.h"

#include "Async/Async.h"
#include "KrtuworksAnnouncementParts.h"
#include "KrtuworksConvert.h"

using KrtuworksConvert::ToStd;

FKrtuworksAnnouncementSession::FKrtuworksAnnouncementSession(std::shared_ptr<krtu::AnnouncementScreen> InScreen, FKrtuworksAnnouncementEnded InOnEnded, TFunction<void()> InOnDisposed)
	: Screen_(std::move(InScreen)), OnEnded(MoveTemp(InOnEnded)), OnDisposed(MoveTemp(InOnDisposed))
{
}

void FKrtuworksAnnouncementSession::WatchChanges(TFunction<void()> Changed)
{
	Screen_->setChangedHandler([Changed]() { AsyncTask(ENamedThreads::GameThread, Changed); });
}

void FKrtuworksAnnouncementSession::ShowAsync(const std::string& Id)
{
	const std::shared_ptr<krtu::AnnouncementScreen> Held = Screen_;
	Async(EAsyncExecution::Thread, [Held, Id]() { Held->show(Id); });
}

void FKrtuworksAnnouncementSession::PressAsync(const FString& Id, TFunction<void(const std::optional<krtu::AnnouncementAction>&)> Done)
{
	const std::shared_ptr<krtu::AnnouncementScreen> Held = Screen_;
	// The press asks the server and waits for the screen's first check: it blocks, so not on the game thread.
	Async(EAsyncExecution::Thread, [Held, Id, Done]() {
		const std::optional<krtu::AnnouncementAction> Action = Held->press(ToStd(Id));
		AsyncTask(ENamedThreads::GameThread, [Done, Action]() { Done(Action); });
	});
}

bool FKrtuworksAnnouncementSession::Settle(const std::optional<krtu::AnnouncementAction>& Action)
{
	if (Action)
	{
		KrtuworksAnnouncementParts::OpenTarget(*Action);
		Finish(Action);
		return true;
	}
	if (!Screen_->isOpen())
	{
		Finish(std::nullopt);
		return true;
	}
	return false;
}

void FKrtuworksAnnouncementSession::Close()
{
	if (bEnded)
	{
		return;
	}
	const std::shared_ptr<krtu::AnnouncementScreen> Held = Screen_;
	Async(EAsyncExecution::Thread, [Held]() { Held->close(); });
	Finish(std::nullopt);
}

void FKrtuworksAnnouncementSession::Finish(const std::optional<krtu::AnnouncementAction>& Action)
{
	if (bEnded)
	{
		return;
	}
	Dispose();
	OnEnded.ExecuteIfBound(Action);
}

void FKrtuworksAnnouncementSession::Dispose()
{
	bEnded = true;
	Screen_->setChangedHandler(nullptr);
	OnDisposed();
}
