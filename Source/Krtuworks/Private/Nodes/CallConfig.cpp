#include "Nodes/CallOperations.h"

#include <stdexcept>

namespace KrtuworksCall
{
	std::optional<krtu::Json> RunConfigOperation(krtu::Client& Client, const std::string& Operation, const krtu::Json& Arguments)
	{
		if (Operation == "refreshExperiments")
		{
			krtu::Json List = krtu::Json::array();
			for (const krtu::Experiment& Experiment : Client.refreshExperiments())
			{
				List.push(krtu::Json::object({{"key", Experiment.key}, {"configKey", Experiment.configKey}, {"group", Experiment.group}, {"value", Experiment.value}}));
			}
			return List;
		}
		if (Operation == "getStatus")
		{
			return Client.getStatus();
		}
		if (Operation == "getTelemetryOptOut")
		{
			return krtu::Json::object({{"optedOut", Client.getTelemetryOptOut()}});
		}
		if (Operation == "setTelemetryOptOut")
		{
			const std::optional<bool> OptOut = Arguments.getBool("optOut");
			if (!OptOut)
			{
				throw std::invalid_argument("the arguments need \"optOut\" (true or false)");
			}
			Client.setTelemetryOptOut(*OptOut);
			return krtu::Json::object({{"optedOut", *OptOut}});
		}
		return std::nullopt;
	}
}
