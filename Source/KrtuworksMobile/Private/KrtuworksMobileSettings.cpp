#include "KrtuworksMobileSettings.h"

std::map<std::string, std::string> FKrtuworksAdUnits::Fallback() const
{
	std::map<std::string, std::string> Out;
	for (const TMap<FString, FString>* Units : {&Interstitial, &Rewarded, &AppOpen, &Banner})
	{
		for (const TPair<FString, FString>& Unit : *Units)
		{
			Out[std::string(TCHAR_TO_UTF8(*Unit.Key))] = std::string(TCHAR_TO_UTF8(*Unit.Value));
		}
	}
	return Out;
}

UKrtuworksMobileSettings::UKrtuworksMobileSettings()
{
	SectionName = TEXT("Krtuworks Mobile");
}
