#include "Nodes/CallOperations.h"

#include <stdexcept>

namespace KrtuworksCall
{
	std::optional<krtu::Json> RunPresenceOperation(krtu::Client& Client, const std::string& Operation, const krtu::Json& Arguments)
	{
		if (Operation == "setPresence")
		{
			std::map<std::string, std::string> Values;
			for (const auto& Member : Arguments["params"].members())
			{
				if (!Member.second.isString())
				{
					throw std::invalid_argument("the values of \"params\" are text");
				}
				Values[Member.first] = Member.second.asString();
			}
			const krtu::PresenceResult Result = Client.setPresence(RequiredString(Arguments, "key"), Values);
			return krtu::Json::object({{"applied", Result.applied}, {"reason", Result.reason}});
		}
		if (Operation == "clearPresence")
		{
			Client.clearPresence();
			return krtu::Json::object();
		}
		if (Operation == "setPresenceVisible")
		{
			const std::optional<bool> Visible = Arguments.getBool("visible");
			if (!Visible)
			{
				throw std::invalid_argument("the arguments need \"visible\" (true or false)");
			}
			Client.setPresenceVisible(*Visible);
			return krtu::Json::object({{"visible", *Visible}});
		}
		return std::nullopt;
	}
}
