#include "KrtuworksSubsystem.h"

#include "KrtuworksConvert.h"

using KrtuworksConvert::ToStd;

void UKrtuworksSubsystem::ClearPresence()
{
	EnqueueWrite([](krtu::Client& C) { C.clearPresence(); });
}

void UKrtuworksSubsystem::SetPresenceGroup(const FString& GroupId, int32 Size)
{
	std::optional<std::string> Group;
	std::optional<int> Count;
	if (!GroupId.IsEmpty())
	{
		Group = ToStd(GroupId);
		if (Size > 0)
		{
			Count = static_cast<int>(Size);
		}
	}
	EnqueueWrite([Group, Count](krtu::Client& C) { C.setPresenceGroup(Group, Count); });
}
