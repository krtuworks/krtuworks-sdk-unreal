#include "Nodes/CallOperations.h"

namespace KrtuworksCall
{
	std::optional<krtu::Json> RunAnnouncementsOperation(krtu::Client& Client, const std::string& Operation, const krtu::Json& Arguments)
	{
		if (Operation == "announcementsPopup")
		{
			return krtu::toJson(Client.announcementsPopup());
		}
		if (Operation == "announcementsInbox")
		{
			return krtu::toJson(Client.announcementsInbox());
		}
		if (Operation == "announcementsUnread")
		{
			return krtu::Json::object({{"unreadCount", Client.announcementsUnread()}});
		}
		if (Operation == "announcementsCheck")
		{
			std::vector<std::pair<std::string, std::string>> Items;
			const krtu::Json& Asked = Arguments["items"];
			if (Asked.isArray())
			{
				for (const krtu::Json& Item : Asked.items())
				{
					Items.emplace_back(RequiredString(Item, "id"), RequiredString(Item, "surface"));
				}
			}
			const std::optional<std::int64_t> Timeout = Arguments.getInt("timeoutMs");
			krtu::Json List = krtu::Json::array();
			for (const krtu::AnnouncementCheck& Check : Client.announcementsCheck(Items, Timeout))
			{
				List.push(krtu::toJson(Check));
			}
			return krtu::Json::object({{"items", List}});
		}
		if (Operation == "announcementsMarkOffered" || Operation == "announcementsClose")
		{
			std::vector<std::string> Ids;
			const krtu::Json& Given = Arguments["ids"];
			if (Given.isArray())
			{
				for (const krtu::Json& Id : Given.items())
				{
					if (Id.isString()) Ids.push_back(Id.asString());
				}
			}
			if (Operation == "announcementsMarkOffered") Client.announcementsMarkOffered(Ids);
			else Client.announcementsClose(Ids, OptionalString(Arguments, "surface").value_or("popup"));
			return krtu::Json::object();
		}
		if (Operation == "announcementsMarkSeen")
		{
			Client.announcementsMarkSeen(RequiredString(Arguments, "id"), RequiredString(Arguments, "surface"));
			return krtu::Json::object();
		}
		if (Operation == "announcementsClick")
		{
			Client.announcementsClick(RequiredString(Arguments, "id"), OptionalString(Arguments, "surface").value_or("popup"));
			return krtu::Json::object();
		}
		if (Operation == "flushAnnouncements")
		{
			const krtu::AnnouncementsFlushResult Sent = Client.flushAnnouncements();
			return krtu::Json::object({{"sent", Sent.sent}, {"stoppedBy", Sent.stoppedBy ? krtu::Json(*Sent.stoppedBy) : krtu::Json()}});
		}
		return std::nullopt;
	}
}
