#include "Nodes/CallOperations.h"

#include <stdexcept>

namespace KrtuworksCall
{
	std::optional<krtu::Json> RunEconomyOperation(krtu::Client& Client, const std::string& Operation, const krtu::Json& Arguments)
	{
		if (Operation == "economyInventory")
		{
			return krtu::toJson(Client.economyInventory());
		}
		if (Operation == "economyKeptInventory")
		{
			const std::optional<krtu::EconomyInventory> Kept = Client.economyKeptInventory();
			return krtu::Json::object({{"inventory", Kept ? krtu::toJson(*Kept) : krtu::Json()}});
		}
		if (Operation == "economyCatalog")
		{
			return krtu::toJson(Client.economyCatalog());
		}
		if (Operation == "purchase")
		{
			return krtu::toJson(Client.purchase(RequiredString(Arguments, "productKey"), RequiredString(Arguments, "offerId"), OptionalString(Arguments, "language")));
		}
		if (Operation == "startPurchase")
		{
			return krtu::toJson(Client.startPurchase(RequiredString(Arguments, "productKey"), RequiredString(Arguments, "offerId"), RequiredString(Arguments, "requestId"),
				OptionalString(Arguments, "language")));
		}
		if (Operation == "sendAuthorization")
		{
			const std::optional<bool> Authorized = Arguments.getBool("authorized");
			if (!Authorized)
			{
				throw std::invalid_argument("the arguments need \"authorized\" (true or false)");
			}
			return krtu::toJson(Client.sendAuthorization(RequiredString(Arguments, "purchaseId"), RequiredString(Arguments, "steamOrderId"), *Authorized));
		}
		if (Operation == "syncPurchase" || Operation == "cancelPurchase" || Operation == "getPurchase")
		{
			const std::string Id = RequiredString(Arguments, "purchaseId");
			return krtu::toJson(Operation == "syncPurchase" ? Client.syncPurchase(Id) : Operation == "cancelPurchase" ? Client.cancelPurchase(Id) : Client.getPurchase(Id));
		}
		if (Operation == "purchases")
		{
			krtu::Json List = krtu::Json::array();
			for (const krtu::Purchase& Purchase : Client.purchases(static_cast<int>(Arguments.getInt("limit").value_or(20))))
			{
				List.push(krtu::toJson(Purchase));
			}
			return krtu::Json::object({{"purchases", List}});
		}
		if (Operation == "fillSlot")
		{
			const std::optional<std::int64_t> Index = Arguments.getInt("index");
			if (!Index)
			{
				throw std::invalid_argument("the arguments need \"index\" (the slot's number)");
			}
			return krtu::toJson(Client.fillSlot(static_cast<int>(*Index), RequiredString(Arguments, "itemKey"), OptionalString(Arguments, "group").value_or("default")));
		}
		if (Operation == "buyItem")
		{
			const std::optional<std::int64_t> Quantity = Arguments.getInt("qty");
			return krtu::toJson(Client.buyItem(RequiredString(Arguments, "itemKey"), Quantity ? std::optional<int>(static_cast<int>(*Quantity)) : std::nullopt));
		}
		if (Operation == "consumeItem")
		{
			const std::optional<std::int64_t> Quantity = Arguments.getInt("qty");
			if (!Quantity)
			{
				throw std::invalid_argument("the arguments need \"qty\" (how many to use up)");
			}
			return krtu::toJson(Client.consume(RequiredString(Arguments, "itemKey"), static_cast<int>(*Quantity)));
		}
		return std::nullopt;
	}
}
