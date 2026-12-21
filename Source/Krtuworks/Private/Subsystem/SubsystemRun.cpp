#include "KrtuworksSubsystem.h"

#include "Async/Async.h"
#include "KrtuworksConvert.h"
#include "KrtuworksTurns.h"
#include "Subsystem/SubsystemTurns.h"

using KrtuworksSubsystemParts::PlayerChanged;
using KrtuworksSubsystemParts::StillPlays;

namespace
{
	/**
	 * `Work` on a thread of its own, then on the game thread `OnDone` (or `OnFailure`). `OwnerOf` (after `Work`, on its
	 * thread) gives the turn the answer belongs to; one with a player is handed over only while that turn lasts.
	 * `Caller`, when given, is the moment the game called in: the work runs only if that player's turn still lasts
	 * when it starts, and as of that moment (Client::atMoment), so a switch while it runs cannot put the first
	 * player's save or report on the next player's account.
	 */
	void RunOnThread(std::shared_ptr<krtu::Client> Held, KrtuworksTurns::CallerTurn Caller, TFunction<void(krtu::Client&)> Work, TFunction<krtu::PlayerTurn(krtu::Client&)> OwnerOf, TFunction<void()> OnDone, TFunction<void(const FKrtuworksError&)> OnFailure)
	{
		if (!Held)
		{
			FKrtuworksError Error;
			Error.Code = TEXT("not_ready");
			Error.Message = TEXT("The Krtuworks SDK did not start: see the log (krtuworks-config.json).");
			OnFailure(Error);
			return;
		}
		Async(EAsyncExecution::Thread, [Held, Caller = MoveTemp(Caller), Work = MoveTemp(Work), OwnerOf = MoveTemp(OwnerOf), OnDone = MoveTemp(OnDone), OnFailure = MoveTemp(OnFailure)]() mutable {
			bool bDone = false;
			krtu::PlayerTurn Owner;
			FKrtuworksError Error;
			try
			{
				KrtuworksTurns::RunAsCaller(*Held, Caller, [&Work](krtu::Client& C) { Work(C); });
				Owner = OwnerOf(*Held);
				bDone = true;
			}
			catch (...)
			{
				Error = KrtuworksConvert::CurrentError();
			}
			std::weak_ptr<krtu::Client> Weak = Held;
			AsyncTask(ENamedThreads::GameThread, [bDone, Owner, Weak, Error = MoveTemp(Error), OnDone = MoveTemp(OnDone), OnFailure = MoveTemp(OnFailure)]() {
				if (bDone && Owner.subject && !StillPlays(Weak, Owner))
				{
					OnFailure(PlayerChanged());
				}
				else if (bDone)
				{
					OnDone();
				}
				else
				{
					OnFailure(Error);
				}
			});
		});
	}
}

void UKrtuworksSubsystem::RunErased(TFunction<void(krtu::Client&)> Work, TFunction<void()> OnDone, TFunction<void(const FKrtuworksError&)> OnFailure)
{
	// The call and its answer belong to the turn of whoever plays when the game asks (nobody's when no one plays).
	KrtuworksTurns::CallerTurn Caller = Client ? KrtuworksTurns::CallerOf(*Client) : std::nullopt;
	const krtu::PlayerTurn Owner = Caller ? Caller->second : krtu::PlayerTurn();
	RunOnThread(Client, MoveTemp(Caller), MoveTemp(Work), [Owner](krtu::Client&) { return Owner; }, MoveTemp(OnDone), MoveTemp(OnFailure));
}

void UKrtuworksSubsystem::RunNamed(TFunction<void(krtu::Client&)> Work, TFunction<std::string()> OwnerOf, TFunction<void()> OnDone, TFunction<void(const FKrtuworksError&)> OnFailure)
{
	RunOnThread(Client, std::nullopt, MoveTemp(Work), [OwnerOf = MoveTemp(OwnerOf)](krtu::Client& C) {
		const std::string Named = OwnerOf();
		if (Named.empty())
		{
			return krtu::PlayerTurn();
		}
		const std::optional<krtu::PlayerTurn> Turn = KrtuworksTurns::TurnOf(C, Named);
		if (!Turn)
		{
			throw krtu::Error("context_changed", "The player changed before the answer reached the game; it was dropped.");
		}
		return *Turn;
	}, MoveTemp(OnDone), MoveTemp(OnFailure));
}
