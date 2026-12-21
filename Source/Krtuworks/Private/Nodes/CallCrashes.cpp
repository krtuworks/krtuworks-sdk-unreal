#include "Nodes/CallOperations.h"

namespace KrtuworksCall
{
	std::optional<krtu::Json> RunCrashesOperation(krtu::Client& Client, const std::string& Operation, const krtu::Json& Arguments)
	{
		if (Operation == "reportCrash")
		{
			const std::optional<std::string> Id = Client.reportCrash(OptionalString(Arguments, "type").value_or(""), OptionalString(Arguments, "message").value_or(""), {}, Arguments.getBool("handled").value_or(true));
			return krtu::Json::object({{"reportId", Id ? krtu::Json(*Id) : krtu::Json()}});
		}
		if (Operation == "myCrashes")
		{
			krtu::Json List = krtu::Json::array();
			for (const krtu::CrashIssueView& Issue : Client.myCrashes())
			{
				List.push(krtu::Json::object({{"id", Issue.id}, {"title", Issue.title}, {"status", Issue.status}, {"fixedIn", Issue.fixedIn ? krtu::Json(*Issue.fixedIn) : krtu::Json()}, {"lastReportedAt", Issue.lastReportedAt}}));
			}
			return krtu::Json::object({{"issues", List}});
		}
		if (Operation == "crashedLastTime")
		{
			const std::optional<krtu::CrashedLastTime> Last = Client.crashedLastTime();
			if (!Last)
			{
				return krtu::Json::object({{"crashedLastTime", krtu::Json()}});
			}
			return krtu::Json::object({{"crashedLastTime", krtu::Json::object({{"at", Last->at}, {"build", Last->build}, {"reportId", Last->reportId ? krtu::Json(*Last->reportId) : krtu::Json()}, {"crashLoop", Last->crashLoop}, {"late", Last->late}})}});
		}
		return std::nullopt;
	}
}
