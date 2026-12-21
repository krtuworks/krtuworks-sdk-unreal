#pragma once

#include "KrtuworksCore/Client.h"

#include <memory>
#include <optional>

namespace KrtuworksSubsystemParts
{
	/** What starting the client learned, filled in as it goes: the validator keeps what was known when a later step failed. */
	struct FStarted
	{
		std::shared_ptr<krtu::Client> Client;
		std::optional<krtu::Options> ValidatorOptions;
		std::shared_ptr<krtu::KeyValueStore> UiStore;
	};

	/** Reads krtuworks-config.json and starts the core client; `Client` stays empty when it cannot start (the reason is logged). */
	void StartClient(FStarted& Started);
}
