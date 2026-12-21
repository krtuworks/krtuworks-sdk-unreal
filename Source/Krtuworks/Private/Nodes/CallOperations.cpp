#include "Nodes/CallOperations.h"

#include <stdexcept>

// One line per subject: a subject's calls are one Call<Subject>.cpp that defines Run<Subject>Operation.
#define KRTU_CALL_SUBJECTS(Each) \
	Each(Files)                  \
	Each(Profile)                \
	Each(Config)                 \
	Each(Leaderboards)           \
	Each(Presence)               \
	Each(Entitlements)           \
	Each(Platform)               \
	Each(Crashes)                \
	Each(Economy)                \
	Each(Announcements)

namespace KrtuworksCall
{
	/** A subject's calls: the result as JSON when the operation is one of its own, nothing otherwise. */
	using Handler = std::optional<krtu::Json> (*)(krtu::Client& Client, const std::string& Operation, const krtu::Json& Arguments);

#define KRTU_CALL_DECLARE(Subject) std::optional<krtu::Json> Run##Subject##Operation(krtu::Client& Client, const std::string& Operation, const krtu::Json& Arguments);
	KRTU_CALL_SUBJECTS(KRTU_CALL_DECLARE)
#undef KRTU_CALL_DECLARE

#define KRTU_CALL_ENTRY(Subject) &Run##Subject##Operation,
	static const Handler Handlers[] = {KRTU_CALL_SUBJECTS(KRTU_CALL_ENTRY)};
#undef KRTU_CALL_ENTRY

	std::optional<std::string> OptionalString(const krtu::Json& Arguments, const char* Name)
	{
		return Arguments.getString(Name);
	}

	std::string RequiredString(const krtu::Json& Arguments, const char* Name)
	{
		const std::optional<std::string> Value = Arguments.getString(Name);
		if (!Value)
		{
			throw std::invalid_argument(std::string("the arguments need \"") + Name + "\"");
		}
		return *Value;
	}

	krtu::Json RunOperation(krtu::Client& Client, const std::string& Operation, const krtu::Json& Arguments)
	{
		for (const Handler Run : Handlers)
		{
			if (const std::optional<krtu::Json> Result = Run(Client, Operation, Arguments))
			{
				return *Result;
			}
		}
		throw std::invalid_argument("\"" + Operation + "\" is not a Krtuworks call");
	}
}
