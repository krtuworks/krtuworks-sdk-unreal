#pragma once

#include "KrtuworksCore/Client.h"
#include "KrtuworksTypes.h"

#include <memory>
#include <optional>

namespace KrtuworksSubsystemParts
{
	/** Whether `Turn` still lasts on `Weak`'s client (false once the client is gone). */
	bool StillPlays(const std::weak_ptr<krtu::Client>& Weak, const krtu::PlayerTurn& Turn);

	/** The turn of the player a notice is about, or none when another plays already. */
	std::optional<krtu::PlayerTurn> NoticeTurn(const std::weak_ptr<krtu::Client>& Weak);

	/** The failure of an answer that reached the game thread after the player changed. */
	FKrtuworksError PlayerChanged();
}
