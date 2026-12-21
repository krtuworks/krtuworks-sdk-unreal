#include "Nodes/CallOperations.h"

namespace KrtuworksCall
{
	std::optional<krtu::Json> RunEntitlementsOperation(krtu::Client& Client, const std::string& Operation, const krtu::Json& Arguments)
	{
		if (Operation == "entitlements" || Operation == "refreshEntitlements")
		{
			krtu::Json Items = krtu::Json::array();
			for (const krtu::Entitlement& Item : Operation == "entitlements" ? Client.entitlements() : Client.refreshEntitlements())
			{
				Items.push(krtu::Json::object({{"sku", Item.sku},
											   {"source", Item.source},
											   {"status", Item.status.empty() ? krtu::Json() : krtu::Json(Item.status)},
											   {"platformProductId", Item.platformProductId.empty() ? krtu::Json() : krtu::Json(Item.platformProductId)},
											   {"checked", Item.checked}}));
			}
			return krtu::Json::object({{"entitlements", Items}});
		}
		if (Operation == "ownsDlc")
		{
			return krtu::Json::object({{"owns", Client.ownsDlc(RequiredString(Arguments, "key"))}});
		}
		return std::nullopt;
	}
}
