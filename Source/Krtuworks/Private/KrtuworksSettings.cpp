#include "KrtuworksSettings.h"

#include "Misc/ConfigCacheIni.h"
#include "KrtuworksConvert.h"
#include "KrtuworksCore/Types.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

UKrtuworksSettings::UKrtuworksSettings()
{
	SectionName = TEXT("Krtuworks SDK");
}

#if WITH_EDITOR
void UKrtuworksSettings::PostInitProperties()
{
	Super::PostInitProperties();
	if (!HasAnyFlags(RF_ClassDefaultObject))
	{
		return;
	}
	ApplyCrashReporterUrl();
	FString Text;
	if (!FFileHelper::LoadFileToString(Text, *KrtuworksConvert::ConfigFilePath()))
	{
		return;
	}
	try
	{
		const FString Slug = KrtuworksConvert::ToFString(krtu::AppConfig::fromJson(KrtuworksConvert::ToStd(Text)).slug);
		if (Slug != AppSlug)
		{
			AppSlug = Slug;
			TryUpdateDefaultConfigFile();
		}
	}
	catch (const std::exception&)
	{
		// Not a krtuworks-config.json: the game's start says so in the log.
	}
}

void UKrtuworksSettings::PostEditChangeProperty(FPropertyChangedEvent& PropertyChangedEvent)
{
	Super::PostEditChangeProperty(PropertyChangedEvent);
	ApplyCrashReporterUrl();
}

void UKrtuworksSettings::ApplyCrashReporterUrl() const
{
	const FString Url = CrashReporterUrl.TrimStartAndEnd();
	if (Url.IsEmpty())
	{
		return;
	}
	const FString File = FPaths::Combine(FPaths::ProjectConfigDir(), FString(TEXT("DefaultEngine.ini")));
	GConfig->LoadFile(File);
	FString Current;
	GConfig->GetString(TEXT("CrashReportClient"), TEXT("DataRouterUrl"), Current, File);
	if (Current == Url)
	{
		return;
	}
	GConfig->SetString(TEXT("CrashReportClient"), TEXT("DataRouterUrl"), *Url, File);
	GConfig->Flush(false, File);
}
#endif
