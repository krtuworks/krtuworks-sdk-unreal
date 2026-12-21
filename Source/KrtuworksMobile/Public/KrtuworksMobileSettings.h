#pragma once

#include <map>
#include <string>

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"

#include "KrtuworksMobileSettings.generated.h"

/** The ad units of one platform, by the placement name the game gives its ads. */
USTRUCT()
struct FKrtuworksAdUnits
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Config, Category = "Krtuworks Mobile")
	TMap<FString, FString> Interstitial;

	UPROPERTY(EditAnywhere, Config, Category = "Krtuworks Mobile")
	TMap<FString, FString> Rewarded;

	UPROPERTY(EditAnywhere, Config, Category = "Krtuworks Mobile")
	TMap<FString, FString> AppOpen;

	UPROPERTY(EditAnywhere, Config, Category = "Krtuworks Mobile")
	TMap<FString, FString> Banner;

	/** Placement name to ad unit id, for every format (a placement has one format, so its name is in one map): the unit it is shown with when the server named none. */
	std::map<std::string, std::string> Fallback() const;
};

/**
 * Project Settings > Plugins > Krtuworks Mobile. What is switched on here is built into the app (the Play Billing,
 * Mobile Ads and Play Games libraries, the StoreKit 2 and Mobile Ads frameworks), so a game uses only what it ships;
 * the build reads the switches from DefaultGame.ini.
 */
UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "Krtuworks Mobile"))
class KRTUWORKSMOBILE_API UKrtuworksMobileSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	UKrtuworksMobileSettings();

	/** In-app purchases: StoreKit 2 on iOS, Google Play Billing on Android. */
	UPROPERTY(EditAnywhere, Config, Category = "Features")
	bool bStore = false;

	/** Ads: Google Mobile Ads with the user messaging platform's consent. Needs the app ids below. */
	UPROPERTY(EditAnywhere, Config, Category = "Features")
	bool bAds = false;

	/** Game identity: Game Center on iOS, Play Games on Android. */
	UPROPERTY(EditAnywhere, Config, Category = "Features")
	bool bGameIdentity = false;

	/** Device proof for the game's own server: App Attest on iOS, Play Integrity on Android. */
	UPROPERTY(EditAnywhere, Config, Category = "Features")
	bool bDeviceProof = false;

	/** The Mobile Ads app id of the Android app (ca-app-pub-...~...). */
	UPROPERTY(EditAnywhere, Config, Category = "Ads")
	FString AdsAndroidAppId;

	/** The Mobile Ads app id of the iOS app. */
	UPROPERTY(EditAnywhere, Config, Category = "Ads")
	FString AdsIosAppId;

	UPROPERTY(EditAnywhere, Config, Category = "Ads")
	FKrtuworksAdUnits AndroidAdUnits;

	UPROPERTY(EditAnywhere, Config, Category = "Ads")
	FKrtuworksAdUnits IosAdUnits;

	/** The Play Games project's application id (the number in the Play Console's Play Games services setup). */
	UPROPERTY(EditAnywhere, Config, Category = "Game identity")
	FString PlayGamesApplicationId;

	/** The OAuth web client id the server exchanges the Play Games auth code with. */
	UPROPERTY(EditAnywhere, Config, Category = "Game identity")
	FString PlayGamesServerClientId;

	/** The number of the Google Cloud project linked to the app in the Play Console, for Play Integrity. */
	UPROPERTY(EditAnywhere, Config, Category = "Device proof")
	FString PlayIntegrityCloudProjectNumber;
};
