#include "KrtuworksMobilePlatform.h"
#include "KrtuworksMobileSettings.h"
#include "KrtuworksSubsystem.h"
#include "Modules/ModuleManager.h"

class FKrtuworksMobileModule : public IModuleInterface
{
public:
	virtual void StartupModule() override
	{
		// The settings page exists on every platform (the editor edits it); the bridges only where a phone's store is.
#if PLATFORM_ANDROID || PLATFORM_IOS
		UKrtuworksSubsystem::SetMobileBridgesFactory([]() { return KrtuworksMobile::MakeBridges(*GetDefault<UKrtuworksMobileSettings>()); });
#endif
	}

	virtual void ShutdownModule() override
	{
#if PLATFORM_ANDROID || PLATFORM_IOS
		UKrtuworksSubsystem::SetMobileBridgesFactory(nullptr);
#endif
	}
};

IMPLEMENT_MODULE(FKrtuworksMobileModule, KrtuworksMobile)
