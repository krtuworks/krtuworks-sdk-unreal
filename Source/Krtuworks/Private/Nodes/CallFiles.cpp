#include "Nodes/CallOperations.h"

#include "KrtuworksCore/Crypto.h"

namespace
{
	krtu::Json VersionJson(const krtu::FileVersion& Version)
	{
		krtu::Json Out = krtu::Json::object({{"id", Version.id}, {"slot", Version.slot}, {"generation", Version.generation}, {"sizeBytes", Version.sizeBytes}, {"sha256", Version.sha256}, {"savedAt", Version.savedAt}, {"fromMerge", Version.fromMerge}, {"queued", Version.queued}});
		if (Version.device)
		{
			Out["device"] = *Version.device;
		}
		if (Version.platformCloud)
		{
			Out["platformCloud"] = *Version.platformCloud;
		}
		return Out;
	}

	krtu::Json SlotsJson(const krtu::SlotList& List)
	{
		krtu::Json Slots = krtu::Json::array();
		for (const krtu::SlotView& Slot : List.slots)
		{
			krtu::Json Devices = krtu::Json::array();
			for (const krtu::FileVersion& Device : Slot.devices)
			{
				Devices.push(VersionJson(Device));
			}
			Slots.push(krtu::Json::object({{"key", Slot.key},
				{"kind", Slot.kind},
				{"name", Slot.name},
				{"retired", Slot.retired},
				{"platformMirror", Slot.platformMirror},
				{"file", Slot.file ? VersionJson(*Slot.file) : krtu::Json()},
				{"conflict", Slot.conflict ? VersionJson(*Slot.conflict) : krtu::Json()},
				{"devices", Devices}}));
		}
		krtu::Json Limits = krtu::Json::object();
		for (const auto& Limit : List.limits)
		{
			Limits[Limit.first] = Limit.second;
		}
		return krtu::Json::object({{"slots", Slots}, {"limits", Limits}});
	}
}

namespace KrtuworksCall
{
	std::optional<krtu::Json> RunFilesOperation(krtu::Client& Client, const std::string& Operation, const krtu::Json& Arguments)
	{
		if (Operation == "listFiles")
		{
			return SlotsJson(Client.listFiles());
		}
		if (Operation == "saveSettings")
		{
			std::optional<krtu::SaveDevice> Device;
			if (const krtu::Json* Given = Arguments.find("device"); Given != nullptr && Given->isObject())
			{
				krtu::SaveDevice Described;
				Described.id = RequiredString(*Given, "id");
				for (const auto& Member : (*Given)["info"].members())
				{
					if (Member.second.isString())
					{
						Described.info[Member.first] = Member.second.asString();
					}
				}
				Device = Described;
			}
			return VersionJson(Client.saveSettings(RequiredString(Arguments, "slot"), krtu::fromBase64(RequiredString(Arguments, "base64")), Device));
		}
		if (Operation == "resolveFile")
		{
			return VersionJson(Client.resolveFile(RequiredString(Arguments, "slot"), RequiredString(Arguments, "keep"), RequiredString(Arguments, "current")));
		}
		if (Operation == "waitingSaves")
		{
			krtu::Json Saves = krtu::Json::array();
			for (const krtu::WaitingSave& Save : Client.waitingSaves(RequiredString(Arguments, "owner")))
			{
				Saves.push(krtu::Json::object({{"uploadId", Save.uploadId}, {"slot", Save.slot}, {"savedAt", Save.savedAt}}));
			}
			return Saves;
		}
		if (Operation == "adoptWaitingSave")
		{
			return VersionJson(Client.adoptWaitingSave(RequiredString(Arguments, "uploadId"), OptionalString(Arguments, "baseVersion")));
		}
		if (Operation == "discardWaitingSave")
		{
			Client.discardWaitingSave(RequiredString(Arguments, "uploadId"));
			return krtu::Json::object();
		}
		return std::nullopt;
	}
}
