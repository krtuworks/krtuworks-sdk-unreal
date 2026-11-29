// Which player's turn an answer belongs to, for handing it to the game thread; no engine types, so it is tested
// without the engine.
#pragma once

#include <functional>
#include <optional>
#include <string>
#include <utility>

#include "KrtuworksCore/Client.h"
#include "KrtuworksCore/Error.h"

namespace KrtuworksTurns
{
	/** Whether `Turn` still lasts on `Client`: the same player, who has not left and come back since. */
	inline bool StillPlays(const krtu::Client& Client, const krtu::PlayerTurn& Turn)
	{
		const krtu::PlayerTurn Now = Client.playerTurn();
		return Now.subject == Turn.subject && Now.generation == Turn.generation;
	}

	/** The turn `Named` plays now; none when nobody is named or another plays. */
	inline std::optional<krtu::PlayerTurn> TurnOf(const krtu::Client& Client, const std::optional<std::string>& Named)
	{
		const krtu::PlayerTurn Now = Client.playerTurn();
		if (!Named || Now.subject != Named)
		{
			return std::nullopt;
		}
		return Now;
	}

	/** The moment and turn a call was made in, when someone played (a call with nobody playing has none). */
	using CallerTurn = std::optional<std::pair<krtu::CallMoment, krtu::PlayerTurn>>;

	inline CallerTurn CallerOf(const krtu::Client& Client)
	{
		const krtu::PlayerTurn Turn = Client.playerTurn();
		if (!Turn.subject)
		{
			return std::nullopt;
		}
		krtu::CallMoment Moment = Client.callMoment();
		Moment.subject = Turn.subject;
		return std::make_pair(std::move(Moment), Turn);
	}

	/**
	 * Runs `Work` for the caller: not at all once their turn is over (context_changed), and as of the call's
	 * moment, so a switch while it runs keeps the save or report the first player's and sends nothing with the
	 * next player's token. Without a caller the work runs as it is.
	 */
	inline void RunAsCaller(krtu::Client& Client, const CallerTurn& Caller, const std::function<void(krtu::Client&)>& Work)
	{
		if (!Caller)
		{
			Work(Client);
			return;
		}
		if (!StillPlays(Client, Caller->second))
		{
			throw krtu::Error("context_changed", "The player changed before the call ran; it was not made.");
		}
		Client.atMoment(Caller->first, [&Client, &Work]() { Work(Client); });
	}
}
