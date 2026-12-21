#include "Nodes/CallOperations.h"

#include "KrtuworksCore/Crypto.h"

#include <stdexcept>

namespace KrtuworksCall
{
	std::optional<krtu::Json> RunLeaderboardsOperation(krtu::Client& Client, const std::string& Operation, const krtu::Json& Arguments)
	{
		if (Operation == "submitScore")
		{
			const std::optional<std::int64_t> Value = Arguments.getInt("value");
			if (!Value)
			{
				throw std::invalid_argument("the arguments need \"value\" (a whole number)");
			}
			const std::optional<std::string> Details = Arguments.getString("details");
			Client.submitScore(RequiredString(Arguments, "key"), *Value, Details ? std::optional<std::string>(krtu::fromBase64(*Details)) : std::nullopt);
			return krtu::Json::object();
		}
		if (Operation == "getLeaderboards")
		{
			krtu::Json Boards = krtu::Json::array();
			for (const krtu::LeaderboardView& Board : Client.getLeaderboards(OptionalString(Arguments, "locale")))
			{
				krtu::Json Item = krtu::Json::object({{"key", Board.key}, {"name", Board.name}, {"sortOrder", Board.sortOrder}, {"display", Board.display}, {"entries", Board.entries}});
				Item["score"] = Board.score ? krtu::Json(*Board.score) : krtu::Json();
				Item["rank"] = Board.rank ? krtu::Json(*Board.rank) : krtu::Json();
				Item["details"] = Board.details ? krtu::Json(krtu::base64(*Board.details)) : krtu::Json();
				Boards.push(Item);
			}
			return krtu::Json::object({{"leaderboards", Boards}});
		}
		if (Operation == "getLeaderboardEntries")
		{
			const krtu::LeaderboardPage Page = Client.getLeaderboardEntries(RequiredString(Arguments, "key"), OptionalString(Arguments, "scope").value_or("global"),
				static_cast<int>(Arguments.getInt("limit").value_or(25)), static_cast<int>(Arguments.getInt("offset").value_or(0)), OptionalString(Arguments, "period"));
			krtu::Json Rows = krtu::Json::array();
			for (const krtu::LeaderboardEntry& Entry : Page.entries)
			{
				krtu::Json Row = krtu::Json::object({{"rank", Entry.rank}, {"score", Entry.score}, {"updatedAt", Entry.updatedAt}, {"you", Entry.you}});
				Row["name"] = Entry.name ? krtu::Json(*Entry.name) : krtu::Json();
				Row["deleted"] = krtu::Json(Entry.deleted);
				Row["details"] = Entry.details ? krtu::Json(krtu::base64(*Entry.details)) : krtu::Json();
				Rows.push(Row);
			}
			krtu::Json Answer = krtu::Json::object({{"key", Page.key}, {"scope", Page.scope}, {"total", Page.total}, {"entries", Rows}});
			if (Page.period)
			{
				Answer["period"] = krtu::Json(*Page.period);
			}
			return Answer;
		}
		if (Operation == "getLeaderboardPeriods")
		{
			const krtu::LeaderboardPeriods Result = Client.getLeaderboardPeriods(RequiredString(Arguments, "key"), static_cast<int>(Arguments.getInt("limit").value_or(25)),
				static_cast<int>(Arguments.getInt("offset").value_or(0)));
			krtu::Json Rows = krtu::Json::array();
			for (const krtu::LeaderboardPeriod& Period : Result.periods)
			{
				Rows.push(krtu::Json::object({{"period", Period.period}, {"startsAt", Period.startsAt}, {"endsAt", Period.endsAt}, {"entries", Period.entries}, {"archived", Period.archived}}));
			}
			krtu::Json Answer = krtu::Json::object({{"key", Result.key}, {"resetKind", Result.resetKind}, {"total", Result.total}, {"periods", Rows}});
			Answer["current"] = Result.current ? krtu::Json(*Result.current) : krtu::Json();
			return Answer;
		}
		return std::nullopt;
	}
}
