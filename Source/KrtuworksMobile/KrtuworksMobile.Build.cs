using System.IO;
using EpicGames.Core;
using UnrealBuildTool;

// The phone's store, ad network and game identity for the Krtuworks SDK on iOS and Android (StoreKit 2 and Play
// Billing, Google Mobile Ads, Game Center and Play Games). What Project Settings > Plugins > Krtuworks Mobile switches
// on is built into the app and nothing else: a game that sells nothing and shows no ads carries none of those libraries.
public class KrtuworksMobile : ModuleRules
{
	private const string Section = "/Script/KrtuworksMobile.KrtuworksMobileSettings";

	public KrtuworksMobile(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		// The Krtuworks core reports failures as exceptions; the bridges throw them to it.
		bEnableExceptions = true;
		PublicDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject", "Engine", "DeveloperSettings", "Krtuworks" });

		if (Target.Platform != UnrealTargetPlatform.IOS && Target.Platform != UnrealTargetPlatform.Android)
		{
			return;
		}

		DirectoryReference ProjectDirectory = Target.ProjectFile != null ? Target.ProjectFile.Directory : null;
		ConfigHierarchy Ini = ConfigCache.ReadHierarchy(ConfigHierarchyType.Game, ProjectDirectory, Target.Platform);
		bool bStore = Flag(Ini, "bStore");
		bool bAds = Flag(Ini, "bAds");
		bool bIdentity = Flag(Ini, "bGameIdentity");
		bool bDeviceProof = Flag(Ini, "bDeviceProof");

		if (Target.Platform == UnrealTargetPlatform.Android)
		{
			PrivateDependencyModuleNames.Add("Launch");
			AdditionalPropertiesForReceipt.Add("AndroidPlugin", Path.Combine(ModuleDirectory, "KrtuworksMobile_UPL_Android.xml"));
			if (bAds)
			{
				Require(Ini, "AdsAndroidAppId", "the Mobile Ads app id of the Android app (an app that starts the ad library without it crashes at launch)");
			}
			if (bIdentity)
			{
				Require(Ini, "PlayGamesApplicationId", "the Play Games application id (Play Games services cannot start without it)");
				Require(Ini, "PlayGamesServerClientId", "the OAuth web client id the server exchanges the Play Games auth code with");
			}
			if (bDeviceProof)
			{
				Require(Ini, "PlayIntegrityCloudProjectNumber", "the number of the Google Cloud project linked to the app in the Play Console (Play Integrity answers no token without it)");
			}
		}
		else
		{
			string ThirdParty = Path.Combine(ModuleDirectory, "ThirdParty", "IOS");
			AdditionalPropertiesForReceipt.Add("IOSPlugin", Path.Combine(ModuleDirectory, "KrtuworksMobile_UPL_IOS.xml"));
			// ARC: the bridges hold completion blocks and the sign-in/store objects across threads.
			bEnableObjCAutomaticReferenceCounting = true;
			PublicFrameworks.Add("Foundation");
			if (bStore)
			{
				PublicFrameworks.Add("StoreKit");
				// StoreKit 2 is a Swift API: the bridge is a small Swift framework built on a Mac (see the SDK's notes).
				AddXcframework("KrtuworksStoreKit", ThirdParty, "build-storekit.sh");
				PublicDefinitions.Add("KRTU_MOBILE_STORE=1");
			}
			if (bIdentity)
			{
				PublicFrameworks.Add("GameKit");
				PublicDefinitions.Add("KRTU_MOBILE_IDENTITY=1");
			}
			if (bDeviceProof)
			{
				// App Attest also needs the app's entitlement com.apple.developer.devicecheck.appattest-environment (see the SDK's notes).
				PublicFrameworks.Add("DeviceCheck");
				PublicDefinitions.Add("KRTU_MOBILE_DEVICE_PROOF=1");
			}
			if (bAds)
			{
				Require(Ini, "AdsIosAppId", "the Mobile Ads app id of the iOS app");
				// Google ships the Mobile Ads SDK and the user messaging platform as xcframeworks; put both in ThirdParty/IOS.
				AddXcframework("GoogleMobileAds", ThirdParty, null);
				AddXcframework("UserMessagingPlatform", ThirdParty, null);
				PublicFrameworks.AddRange(new string[] { "AdSupport", "AppTrackingTransparency", "AudioToolbox", "AVFoundation", "CoreMedia", "CoreTelephony", "MessageUI", "SafariServices", "StoreKit", "WebKit" });
				PublicDefinitions.Add("KRTU_MOBILE_ADS=1");
			}
		}
	}

	private static bool Flag(ConfigHierarchy Ini, string Key)
	{
		bool bValue;
		return Ini != null && Ini.GetBool(Section, Key, out bValue) && bValue;
	}

	private static void Require(ConfigHierarchy Ini, string Key, string Meaning)
	{
		string Value;
		if (Ini == null || !Ini.GetString(Section, Key, out Value) || string.IsNullOrWhiteSpace(Value))
		{
			throw new BuildException("Krtuworks Mobile: Project Settings > Plugins > Krtuworks Mobile needs " + Key + ": " + Meaning + ".");
		}
	}

	private void AddXcframework(string Name, string Folder, string Script)
	{
		string FrameworkPath = Path.Combine(Folder, Name + ".xcframework");
		if (!System.IO.Directory.Exists(FrameworkPath))
		{
			throw new BuildException("Krtuworks Mobile: " + Name + ".xcframework is missing from " + Folder + (Script != null ? " (build it on a Mac with " + Script + ")." : " (download it from Google and copy it there)."));
		}
		PublicAdditionalFrameworks.Add(new Framework(Name, FrameworkPath, Framework.FrameworkMode.LinkAndCopy));
	}
}
