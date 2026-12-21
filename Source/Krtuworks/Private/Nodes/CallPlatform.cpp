#include "Nodes/CallOperations.h"

#include <stdexcept>

namespace
{
	/** The nodes' {platformLink: {platform, platformAccountId, state}} answer. */
	krtu::Json PlatformLinkJson(const krtu::PlatformLink& Link)
	{
		return krtu::Json::object({{"platformLink", krtu::Json::object({{"platform", Link.platform}, {"platformAccountId", Link.platformAccountId}, {"state", Link.state}})}});
	}
}

namespace KrtuworksCall
{
	std::optional<krtu::Json> RunPlatformOperation(krtu::Client& Client, const std::string& Operation, const krtu::Json& Arguments)
	{
		if (Operation == "syncPlatformAchievements")
		{
			const krtu::PlatformSyncResult Result = Client.syncPlatformAchievements();
			krtu::Json Here = krtu::Json::array();
			krtu::Json There = krtu::Json::array();
			krtu::Json Clear = krtu::Json::array();
			krtu::Json StatsImported = krtu::Json::array();
			krtu::Json StatsThere = krtu::Json::array();
			for (const std::string& Id : Result.unlockedHere)
			{
				Here.push(Id);
			}
			for (const std::string& Id : Result.toPlatform)
			{
				There.push(Id);
			}
			for (const std::string& Id : Result.toClear)
			{
				Clear.push(Id);
			}
			for (const std::string& Key : Result.statsImported)
			{
				StatsImported.push(Key);
			}
			for (const std::string& Id : Result.statsToPlatform)
			{
				StatsThere.push(Id);
			}
			return krtu::Json::object({{"unlockedHere", Here}, {"toPlatform", There}, {"toClear", Clear}, {"statsImported", StatsImported}, {"statsToPlatform", StatsThere}});
		}
		if (Operation == "answerPlatformConsent")
		{
			const std::optional<bool> Allow = Arguments.getBool("allow");
			if (!Allow)
			{
				throw std::invalid_argument("the arguments need \"allow\" (true or false)");
			}
			return PlatformLinkJson(Client.answerPlatformConsent(*Allow));
		}
		if (Operation == "platformLinks")
		{
			krtu::Json Links = krtu::Json::array();
			for (const krtu::PlatformLink& Link : Client.platformLinks())
			{
				Links.push(PlatformLinkJson(Link)["platformLink"]);
			}
			return krtu::Json::object({{"links", Links}});
		}
		if (Operation == "answerPlatformLinkConsent")
		{
			const std::optional<bool> Allow = Arguments.getBool("allow");
			if (!Allow)
			{
				throw std::invalid_argument("the arguments need \"allow\" (true or false)");
			}
			return PlatformLinkJson(Client.answerPlatformLinkConsent(RequiredString(Arguments, "platform"), RequiredString(Arguments, "platformAccountId"), *Allow));
		}
		if (Operation == "removePlatformLink")
		{
			return krtu::Json::object({{"removed", Client.removePlatformLink(RequiredString(Arguments, "platform"), RequiredString(Arguments, "platformAccountId"))}});
		}
		if (Operation == "syncPlatformFiles")
		{
			Client.syncPlatformFiles();
			return krtu::Json::object();
		}
		if (Operation == "platformLink")
		{
			const std::optional<krtu::PlatformLink> Link = Client.platformLink();
			return Link ? PlatformLinkJson(*Link) : krtu::Json::object({{"platformLink", krtu::Json()}});
		}
		return std::nullopt;
	}
}
