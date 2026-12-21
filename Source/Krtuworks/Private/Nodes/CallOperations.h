#pragma once

#include "KrtuworksCore/Client.h"

#include <optional>
#include <string>

namespace KrtuworksCall
{
	/** The named call's result as JSON; throws std::invalid_argument for a name no subject knows. */
	krtu::Json RunOperation(krtu::Client& Client, const std::string& Operation, const krtu::Json& Arguments);

	/** The text argument `Name`, or nothing when it is absent or not text. */
	std::optional<std::string> OptionalString(const krtu::Json& Arguments, const char* Name);

	/** The text argument `Name`; throws std::invalid_argument when it is missing. */
	std::string RequiredString(const krtu::Json& Arguments, const char* Name);
}
