#include "Subsystem/SubsystemTurns.h"

#include "KrtuworksTurns.h"

namespace KrtuworksSubsystemParts
{
	/** Whether `Turn` still lasts on `Weak`'s client (false once the client is gone). */
	bool StillPlays(const std::weak_ptr<krtu::Client>& Weak, const krtu::PlayerTurn& Turn)
	{
		const std::shared_ptr<krtu::Client> Held = Weak.lock();
		return Held && KrtuworksTurns::StillPlays(*Held, Turn);
	}

	/** The turn of the player a notice is about (the core names them inside the handler), or none when another plays already. */
	std::optional<krtu::PlayerTurn> NoticeTurn(const std::weak_ptr<krtu::Client>& Weak)
	{
		const std::shared_ptr<krtu::Client> Held = Weak.lock();
		return Held ? KrtuworksTurns::TurnOf(*Held, Held->callMoment().subject) : std::nullopt;
	}

	/** A player's answer that reaches the game thread after the player changed is not the game's to show. */
	FKrtuworksError PlayerChanged()
	{
		FKrtuworksError Error;
		Error.Code = TEXT("context_changed");
		Error.Message = TEXT("The player changed before the answer reached the game; it was dropped.");
		return Error;
	}
}
