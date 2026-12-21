#include "Subsystem/SubsystemDevice.h"

#include "GenericPlatform/GenericApplication.h"
#include "Kismet/GameplayStatics.h"
#include "KrtuworksConvert.h"
#include "KrtuworksPlatform.h"

using KrtuworksConvert::ToStd;

namespace KrtuworksSubsystemParts
{
	/** The first half of a UTF-16 pair (UE 5.3's TChar has no such test). */
	static bool IsHighSurrogate(TCHAR Unit)
	{
		return Unit >= 0xD800 && Unit <= 0xDBFF;
	}

	std::optional<std::string> Clip(const FString& Text, int32 Max)
	{
		const FString Trimmed = Text.TrimStartAndEnd();
		if (Trimmed.IsEmpty())
		{
			return std::nullopt;
		}
		FString Clipped = Trimmed.Left(Max);
		// A pair of UTF-16 units is one character: a cut between its halves leaves the first half out.
		if (Clipped.Len() > 0 && IsHighSurrogate(Clipped[Clipped.Len() - 1]) && Trimmed.Len() > Clipped.Len())
		{
			Clipped.LeftChopInline(1);
		}
		return ToStd(Clipped);
	}

	krtu::DeviceInfo DeviceDescription()
	{
		krtu::DeviceInfo Device;
		Device.os = KrtuworksPlatform::OsName();
		Device.osVersion = Clip(FPlatformMisc::GetOSVersion(), 40);
		Device.model = Clip(FPlatformMisc::GetDeviceMakeAndModel(), 80);
		Device.gpu = Clip(FPlatformMisc::GetPrimaryGPUBrand(), 120);
		const uint32 RamGb = FPlatformMemory::GetPhysicalGBRam();
		if (RamGb > 0)
		{
			Device.ramMb = static_cast<int>(RamGb) * 1024;
		}
		FDisplayMetrics Metrics;
		FDisplayMetrics::RebuildDisplayMetrics(Metrics);
		if (Metrics.PrimaryDisplayWidth > 0 && Metrics.PrimaryDisplayHeight > 0)
		{
			Device.screenWidth = Metrics.PrimaryDisplayWidth;
			Device.screenHeight = Metrics.PrimaryDisplayHeight;
		}
		return Device;
	}

	bool IsConsole()
	{
		const FString Name = UGameplayStatics::GetPlatformName();
		return Name == FString(TEXT("PS4")) || Name == FString(TEXT("PS5")) || Name == FString(TEXT("XboxOne")) || Name == FString(TEXT("XSX")) || Name == FString(TEXT("Switch"));
	}
}
