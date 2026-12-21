#include "KrtuworksSubsystem.h"

#include "KrtuworksConvert.h"
#include "KrtuworksCrashWatch.h"
#include "KrtuworksPlatform.h"
#include "Misc/CoreDelegates.h"
#include "Ui/KrtuworksUiHost.h"
#include "Ui/KrtuworksUiLook.h"

#include <chrono>
#include <future>
#include <thread>

using KrtuworksConvert::ToFString;

namespace
{
	/** Quitting waits this long for the session's end and the queues' last write (then the game goes anyway). */
	constexpr auto ShutdownWait = std::chrono::seconds(2);
}

void UKrtuworksSubsystem::Deinitialize()
{
	if (CrashWatch)
	{
		if (Client)
		{
			Client->setPlayerChangingHandler(nullptr);
		}
		CrashWatch->Stop();
		CrashWatch.reset();
	}
	FCoreDelegates::ApplicationWillEnterBackgroundDelegate.Remove(BackgroundHandle);
	FCoreDelegates::ApplicationHasEnteredForegroundDelegate.Remove(ForegroundHandle);
	if (Writes)
	{
		Writes->WaitUntilEmpty();
	}
	if (UiHost)
	{
		// Anyone waiting on a screen is let go before the client shuts down.
		UiHost->Shutdown();
	}
	if (UiSlot)
	{
		UiSlot->Set(nullptr);
	}
	if (const std::shared_ptr<krtu::Client> Held = MoveTemp(Client))
	{
		Held->setIdentityChangedHandler(nullptr);
		Held->setMergeSettledHandler(nullptr);
		Held->setLinkReminderHandler(nullptr);
		Held->setBugFixedHandler(nullptr);
		Held->setCrashFixedHandler(nullptr);
		Held->setCrashedLateHandler(nullptr);
		Held->setPlatformLinkNoticeHandler(nullptr);
		Held->setPlatformSaveConflictHandler(nullptr);
		// The shutdown ends the session over the network: it goes on its own thread, which keeps the client
		// alive until it is done, and quitting waits for it at most a moment.
		const std::shared_ptr<std::promise<void>> Done = std::make_shared<std::promise<void>>();
		std::future<void> Finished = Done->get_future();
		std::thread([Held, Done]() {
			try
			{
				Held->shutdown();
			}
			catch (...)
			{
				// Quitting anyway: what waits stays in the store for the next launch.
			}
			Done->set_value();
		}).detach();
		if (Finished.wait_for(ShutdownWait) != std::future_status::ready)
		{
			// The engine is about to take its HTTP module down: a session end still on the wire must not touch it after that.
			Held->closeNetwork();
		}
	}
	Super::Deinitialize();
}

bool UKrtuworksSubsystem::IsReady() const
{
	return Client != nullptr;
}

FKrtuworksPlayer UKrtuworksSubsystem::GetPlayer() const
{
	return Client ? KrtuworksConvert::ToPlayer(Client->player()) : FKrtuworksPlayer();
}

FString UKrtuworksSubsystem::GetEnvironment() const
{
	return Client ? ToFString(Client->environment()) : FString();
}

FString UKrtuworksSubsystem::GetAppType() const
{
	return Client ? ToFString(Client->appType()) : FString();
}

void UKrtuworksSubsystem::OnEnterBackground()
{
	if (Client)
	{
		Client->setForeground(false);
	}
	if (CrashWatch)
	{
		CrashWatch->SetForeground(false);
	}
}

void UKrtuworksSubsystem::OnEnterForeground()
{
	if (Client)
	{
		Client->setForeground(true);
	}
	if (CrashWatch)
	{
		CrashWatch->SetForeground(true);
	}
	KrtuworksPlatform::Resumed();
}
