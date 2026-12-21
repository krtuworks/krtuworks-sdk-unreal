#include "Nodes/CallOperations.h"

namespace KrtuworksCall
{
	std::optional<krtu::Json> RunProfileOperation(krtu::Client& Client, const std::string& Operation, const krtu::Json& Arguments)
	{
		if (Operation == "getProfile" || Operation == "updateProfile")
		{
			const krtu::PlayerProfile Profile = Operation == "getProfile" ? Client.getProfile() : Client.updateProfile(Arguments["fields"]);
			krtu::Json Fields = krtu::Json::object();
			for (const auto& Field : Profile.fields)
			{
				Fields[Field.first] = Field.second;
			}
			return krtu::Json::object({{"fields", Fields}, {"updatedAt", Profile.updatedAt ? krtu::Json(*Profile.updatedAt) : krtu::Json()}});
		}
		if (Operation == "reportAvatar")
		{
			const std::optional<std::string> Note = OptionalString(Arguments, "note");
			const bool Already = Client.reportAvatar(RequiredString(Arguments, "subject"), RequiredString(Arguments, "reason"), Note.value_or(""));
			return krtu::Json::object({{"already", Already}});
		}
		if (Operation == "requestGuestDeletion")
		{
			return krtu::Json::object({{"deletionDate", Client.requestGuestDeletion()}});
		}
		if (Operation == "cancelGuestDeletion")
		{
			return krtu::Json::object({{"status", Client.cancelGuestDeletion()}});
		}
		if (Operation == "guestDataExport")
		{
			return Client.guestDataExport(Arguments.getBool("request").value_or(false));
		}
		return std::nullopt;
	}
}
