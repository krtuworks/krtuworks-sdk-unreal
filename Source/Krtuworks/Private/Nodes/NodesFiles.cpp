#include "KrtuworksNodes.h"

#include "KrtuworksConvert.h"
#include "KrtuworksCore/Client.h"
#include "KrtuworksSubsystem.h"

using KrtuworksConvert::ToFString;
using KrtuworksConvert::ToStd;

// ── Files ───────────────────────────────────────────────────────────────

UKrtuworksSaveFile* UKrtuworksSaveFile::SaveFile(const UObject* WorldContextObject, const FString& Slot, const TArray<uint8>& Bytes, const FString& BaseVersion)
{
	UKrtuworksSaveFile* Node = NewObject<UKrtuworksSaveFile>();
	Node->Slot = Slot;
	Node->Bytes = Bytes;
	Node->BaseVersion = BaseVersion;
	Node->Attach(WorldContextObject);
	return Node;
}

void UKrtuworksSaveFile::Activate()
{
	if (FailIfNotReady())
	{
		return;
	}
	std::optional<std::string> Base;
	if (!BaseVersion.IsEmpty())
	{
		Base = ToStd(BaseVersion);
	}
	TWeakObjectPtr<UKrtuworksSaveFile> Self(this);
	Subsystem->Run<krtu::FileVersion>(
		[SlotKey = ToStd(Slot), Data = KrtuworksConvert::ToBytes(Bytes), Base](krtu::Client& C) { return C.saveFile(SlotKey, Data, Base); },
		[Self](const krtu::FileVersion& Version) {
			if (Self.IsValid())
			{
				Self->OnSuccess.Broadcast(KrtuworksConvert::ToFileVersion(Version));
				Self->SetReadyToDestroy();
			}
		},
		[Self](const FKrtuworksError& Error) {
			if (Self.IsValid())
			{
				Self->Fail(Error);
			}
		});
}

UKrtuworksReadFile* UKrtuworksReadFile::ReadFile(const UObject* WorldContextObject, const FString& Slot, const FString& HeldVersion)
{
	UKrtuworksReadFile* Node = NewObject<UKrtuworksReadFile>();
	Node->Slot = Slot;
	Node->HeldVersion = HeldVersion;
	Node->Attach(WorldContextObject);
	return Node;
}

void UKrtuworksReadFile::Activate()
{
	if (FailIfNotReady())
	{
		return;
	}
	std::optional<std::string> Held;
	if (!HeldVersion.IsEmpty())
	{
		Held = ToStd(HeldVersion);
	}
	TWeakObjectPtr<UKrtuworksReadFile> Self(this);
	Subsystem->Run<std::optional<krtu::FileRead>>(
		[SlotKey = ToStd(Slot), Held](krtu::Client& C) { return C.readFile(SlotKey, std::nullopt, Held); },
		[Self](const std::optional<krtu::FileRead>& Read) {
			if (!Self.IsValid())
			{
				return;
			}
			FKrtuworksFileRead Out;
			Out.bUnchanged = !Read.has_value();
			if (Read)
			{
				Out.Bytes = KrtuworksConvert::ToArray(Read->bytes);
				Out.VersionId = ToFString(Read->versionId.value_or(""));
				Out.Generation = Read->generation;
				Out.bNewerLocalSave = Read->newerLocalSave;
			}
			Self->OnSuccess.Broadcast(Out);
			Self->SetReadyToDestroy();
		},
		[Self](const FKrtuworksError& Error) {
			if (Self.IsValid())
			{
				Self->Fail(Error);
			}
		});
}
