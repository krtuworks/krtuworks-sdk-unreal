// iOS: the store bridge over StoreKit 2 (a small Swift framework, ThirdParty/IOS/KrtuworksStoreKit), the game identity
// bridge over GameKit, and the ads bridge over the Google Mobile Ads SDK with the user messaging platform's consent.
// The SDK calls every bridge from its own threads and each one blocks the caller; UI work hops to the main thread.
#include "KrtuworksMobilePlatform.h"

#include "KrtuworksCore/AnswerWait.h"
#include "KrtuworksCore/Crypto.h"
#include "KrtuworksCore/Error.h"
#include "KrtuworksCore/Json.h"
#include "KrtuworksMobileSettings.h"

#import <Foundation/Foundation.h>
#import <GameKit/GameKit.h>
#import <UIKit/UIKit.h>
#ifdef KRTU_MOBILE_DEVICE_PROOF
#import <DeviceCheck/DeviceCheck.h>
#endif
#ifdef KRTU_MOBILE_STORE
#import <KrtuworksStoreKit/KrtuworksStoreKit-Swift.h>
#endif
#ifdef KRTU_MOBILE_ADS
#import <GoogleMobileAds/GoogleMobileAds.h>
#import <UserMessagingPlatform/UserMessagingPlatform.h>
#endif

#include <chrono>
#include <map>
#include <memory>
#include <optional>
#include <string>

namespace
{
	std::string Std(NSString* Text)
	{
		return Text == nil ? std::string() : std::string([Text UTF8String]);
	}

	NSString* Ns(const std::string& Text)
	{
		return [NSString stringWithUTF8String:Text.c_str()];
	}

	/** Runs `Start` and blocks the calling (SDK) thread until it calls its completion, or `Seconds` pass (then `Fallback`). */
	std::string Await(double Seconds, const std::string& Fallback, void (^Start)(void (^Done)(NSString*)))
	{
		dispatch_semaphore_t Semaphore = dispatch_semaphore_create(0);
		__block std::string Answer = Fallback;
		Start(^(NSString* Text) {
			Answer = Std(Text);
			dispatch_semaphore_signal(Semaphore);
		});
		dispatch_semaphore_wait(Semaphore, dispatch_time(DISPATCH_TIME_NOW, static_cast<int64_t>(Seconds * NSEC_PER_SEC)));
		return Answer;
	}

	/** The top view controller, for the sheets GameKit and the ad network present. Main thread only. */
	UIViewController* TopController()
	{
		UIWindow* Window = nil;
		for (UIScene* Scene in UIApplication.sharedApplication.connectedScenes)
		{
			if ([Scene isKindOfClass:UIWindowScene.class] && Scene.activationState == UISceneActivationStateForegroundActive)
			{
				for (UIWindow* Candidate in static_cast<UIWindowScene*>(Scene).windows)
				{
					if (Candidate.isKeyWindow)
					{
						Window = Candidate;
					}
				}
			}
		}
		UIViewController* Top = Window.rootViewController;
		while (Top.presentedViewController != nil)
		{
			Top = Top.presentedViewController;
		}
		return Top;
	}

	void OnMain(void (^Work)())
	{
		if ([NSThread isMainThread])
		{
			Work();
		}
		else
		{
			dispatch_async(dispatch_get_main_queue(), Work);
		}
	}

	/** Runs `Work` on the main thread and returns once it has run: the caller reads what the block wrote. */
	void OnMainAndWait(void (^Work)())
	{
		if ([NSThread isMainThread])
		{
			Work();
		}
		else
		{
			dispatch_sync(dispatch_get_main_queue(), Work);
		}
	}

#ifdef KRTU_MOBILE_STORE
	krtu::Json Parsed(const std::string& Text)
	{
		const std::optional<krtu::Json> Json = krtu::Json::parse(Text);
		if (!Json || !Json->isObject())
		{
			throw krtu::Error("bridge_failed", "The StoreKit bridge's answer is not a JSON object.");
		}
		if (const std::optional<std::string> Failure = Json->getString("error"))
		{
			throw krtu::Error(*Failure, "The store did not answer.");
		}
		return *Json;
	}

	/// The App Store's own proof for the server: the signed transaction.
	krtu::StoreProof ProofOf(const krtu::Json& Json)
	{
		return krtu::StoreProof{Json.getString("store").value_or("APP_STORE"), Json.getString("transactionId").value_or(""), Json.getString("productId").value_or(""),
			krtu::Json::object({{"store", "APP_STORE"}, {"signedTransaction", Json.getString("payload").value_or("")}})};
	}

	std::vector<krtu::StoreProof> ProofsOf(const krtu::Json& Answer)
	{
		std::vector<krtu::StoreProof> Out;
		if (Answer["proofs"].isArray())
		{
			for (const krtu::Json& Item : Answer["proofs"].items())
			{
				Out.push_back(ProofOf(Item));
			}
		}
		return Out;
	}

	class FIosStore : public krtu::IMobileStoreBridge
	{
	public:
		FIosStore()
		{
			[KrtuStoreKit start];
		}

		bool appFinishes() override
		{
			// StoreKit keeps a transaction open until the app finishes it.
			return true;
		}

		std::string storefront() override
		{
			return Parsed(Await(15, "{}", ^(void (^Done)(NSString*)) { [KrtuStoreKit storefront:Done]; })).getString("country").value_or("");
		}

		std::vector<krtu::StoreProduct> listProducts(const std::vector<krtu::StoreSku>& Skus) override
		{
			krtu::Json List = krtu::Json::array();
			for (const krtu::StoreSku& Sku : Skus)
			{
				List.push(Sku.id);
			}
			NSString* Text = Ns(List.dump());
			const krtu::Json Answer = Parsed(Await(30, "{\"error\":\"store_unavailable\"}", ^(void (^Done)(NSString*)) { [KrtuStoreKit listProducts:Text completion:Done]; }));
			std::vector<krtu::StoreProduct> Out;
			if (Answer["products"].isArray())
			{
				for (const krtu::Json& Item : Answer["products"].items())
				{
					Out.push_back(krtu::storeProductOf(Item));
				}
			}
			return Out;
		}

		krtu::StorePurchase purchase(const krtu::StoreSku& Sku, const std::string& AccountToken) override
		{
			NSString* Product = Ns(Sku.id);
			NSString* Token = Ns(AccountToken);
			// The player may take long in the sheet; past a quarter of an hour the transaction arrives through listUnfinished.
			const krtu::Json Answer = Parsed(Await(900, "{\"kind\":\"pending\"}", ^(void (^Done)(NSString*)) { [KrtuStoreKit purchase:Product accountToken:Token completion:Done]; }));
			const std::string Kind = Answer.getString("kind").value_or("failed");
			krtu::StorePurchase Result;
			Result.reason = Answer.getString("reason").value_or("");
			if (Kind == "purchased")
			{
				Result.kind = krtu::StorePurchaseKind::Purchased;
				Result.proof = ProofOf(Answer["proof"]);
			}
			else if (Kind == "pending")
			{
				Result.kind = krtu::StorePurchaseKind::Pending;
			}
			else if (Kind == "cancelled")
			{
				Result.kind = krtu::StorePurchaseKind::Cancelled;
			}
			return Result;
		}

		std::vector<krtu::StoreProof> listUnfinished() override
		{
			return ProofsOf(Parsed(Await(30, "{\"error\":\"store_unavailable\"}", ^(void (^Done)(NSString*)) { [KrtuStoreKit listUnfinished:Done]; })));
		}

		std::vector<krtu::StoreProof> listHistory() override
		{
			return ProofsOf(Parsed(Await(60, "{\"error\":\"store_unavailable\"}", ^(void (^Done)(NSString*)) { [KrtuStoreKit listHistory:Done]; })));
		}

		void finish(const krtu::StoreProof& Proof, const krtu::ServerGrantReceipt&) override
		{
			NSString* Id = Ns(Proof.transactionId);
			Await(30, "{}", ^(void (^Done)(NSString*)) { [KrtuStoreKit finish:Id completion:Done]; });
		}

		krtu::StoreRefundStatus beginRefundRequest(const std::string& TransactionId) override
		{
			NSString* Id = Ns(TransactionId);
			// A sheet nobody answered is not a request the store received: it ends like a closed sheet, and the player can open it again.
			krtu::Json Answer;
			try
			{
				Answer = Parsed(Await(120, "{\"error\":\"timeout\"}", ^(void (^Done)(NSString*)) { [KrtuStoreKit beginRefundRequest:Id completion:Done]; }));
			}
			catch (const krtu::Error& Failure)
			{
				if (Failure.code() == "timeout")
				{
					return krtu::StoreRefundStatus::Cancelled;
				}
				throw;
			}
			// Only an explicit status counts: an answer that says neither is not a request the store received.
			const std::string Status = Answer.getString("status").value_or("");
			if (Status == "success")
			{
				return krtu::StoreRefundStatus::Success;
			}
			if (Status == "cancelled")
			{
				return krtu::StoreRefundStatus::Cancelled;
			}
			throw krtu::Error("refund_unavailable", "The store did not say how the refund request ended.");
		}
	};
#endif

	/** Game Center: the signed proof of the local player. GameKit signs in at launch through the authenticate handler. */
	class FIosIdentity : public krtu::IPlatformIdentityBridge
	{
	public:
		FIosIdentity() : FirstAnswer(std::make_shared<krtu::AnswerWait>())
		{
			std::shared_ptr<krtu::AnswerWait> Wait = FirstAnswer;
			OnMain(^{
				GKLocalPlayer.localPlayer.authenticateHandler = ^(UIViewController* Controller, NSError*) {
					if (Controller != nil)
					{
						[TopController() presentViewController:Controller animated:YES completion:nil];
					}
					Wait->answer();
				};
			});
		}

		std::optional<krtu::PlatformIdentityProof> getProof(const krtu::CancelToken& Cancel) override
		{
			GKLocalPlayer* Player = GKLocalPlayer.localPlayer;
			// GameKit signs the player in a moment after the app starts and says so through the handler: its first answer is waited for,
			// a little, on this SDK thread (the handler is delivered on the main thread, which is never the one waiting).
			if (!Player.isAuthenticated && ![NSThread isMainThread])
			{
				FirstAnswer->wait(std::chrono::seconds(10), Cancel);
			}
			if (!Player.isAuthenticated)
			{
				return std::nullopt;
			}
			dispatch_semaphore_t Semaphore = dispatch_semaphore_create(0);
			__block std::optional<krtu::Json> Proof;
			[Player fetchItemsForIdentityVerificationSignature:^(NSURL* PublicKeyUrl, NSData* Signature, NSData* Salt, uint64_t Timestamp, NSError* Error) {
				if (Error == nil && PublicKeyUrl != nil && Signature != nil && Salt != nil)
				{
					Proof = krtu::Json::object({{"playerIdKind", "TEAM"}, {"playerId", Std(Player.teamPlayerID)}, {"teamPlayerId", Std(Player.teamPlayerID)},
						{"gamePlayerId", Std(Player.gamePlayerID)}, {"bundleId", Std(NSBundle.mainBundle.bundleIdentifier)}, {"publicKeyUrl", Std(PublicKeyUrl.absoluteString)},
						{"signature", Std([Signature base64EncodedStringWithOptions:0])}, {"salt", Std([Salt base64EncodedStringWithOptions:0])},
						{"timestamp", static_cast<std::int64_t>(Timestamp)}});
				}
				dispatch_semaphore_signal(Semaphore);
			}];
			dispatch_semaphore_wait(Semaphore, dispatch_time(DISPATCH_TIME_NOW, 30 * NSEC_PER_SEC));
			if (!Proof)
			{
				return std::nullopt;
			}
			return krtu::PlatformIdentityProof{"GAME_CENTER", "gameCenter", *Proof};
		}

	private:
		std::shared_ptr<krtu::AnswerWait> FirstAnswer;
	};
}

#ifdef KRTU_MOBILE_ADS
/** A full-screen content delegate that settles a wait when the ad is dismissed or fails to show. */
@interface KrtuAdDelegate : NSObject <GADFullScreenContentDelegate>
@property(nonatomic) dispatch_semaphore_t Done;
@property(nonatomic) BOOL Shown;
@property(nonatomic, copy) NSString* Reason;
@end

@implementation KrtuAdDelegate
- (void)adWillPresentFullScreenContent:(id<GADFullScreenPresentingAd>)ad
{
	self.Shown = YES;
}
- (void)ad:(id<GADFullScreenPresentingAd>)ad didFailToPresentFullScreenContentWithError:(NSError*)error
{
	self.Reason = [@"show failed: " stringByAppendingString:error.localizedDescription];
	dispatch_semaphore_signal(self.Done);
}
- (void)adDidDismissFullScreenContent:(id<GADFullScreenPresentingAd>)ad
{
	dispatch_semaphore_signal(self.Done);
}
@end

/** The request for one ad; AdMob's `npa=1` when the server allows only ads that are not personalized. */
static GADRequest* RequestFor(bool NonPersonalized)
{
	GADRequest* Request = [GADRequest request];
	if (NonPersonalized)
	{
		GADExtras* Extras = [[GADExtras alloc] init];
		Extras.additionalParameters = @{@"npa": @"1"};
		[Request registerAdNetworkExtras:Extras];
	}
	return Request;
}

/** A placement's banner: the view, its place, and the impressions the network counted since they were last taken. */
@interface KrtuBanner : NSObject <GADBannerViewDelegate>
@property(nonatomic, strong) GADBannerView* View;
@property(nonatomic, copy) NSString* Position;
@property(nonatomic) bool NonPersonalized;
@property(nonatomic) NSInteger Impressions;
@property(nonatomic, strong) dispatch_semaphore_t Loaded;
@property(nonatomic, copy) NSString* Failure;
@end

@implementation KrtuBanner
- (void)bannerViewDidReceiveAd:(GADBannerView*)bannerView
{
	dispatch_semaphore_signal(self.Loaded);
}
- (void)bannerView:(GADBannerView*)bannerView didFailToReceiveAdWithError:(NSError*)error
{
	self.Failure = [@"load failed: " stringByAppendingString:error.localizedDescription];
	dispatch_semaphore_signal(self.Loaded);
}
- (void)bannerViewDidRecordImpression:(GADBannerView*)bannerView
{
	self.Impressions += 1;
}
@end

/** An anchored adaptive banner as wide as the safe area of the screen. */
static GADAdSize BannerSize()
{
	UIView* Root = TopController().view;
	const CGFloat Width = CGRectGetWidth(UIEdgeInsetsInsetRect(Root.bounds, Root.safeAreaInsets));
	return GADCurrentOrientationAnchoredAdaptiveBannerAdSizeWithWidth(Width);
}

namespace
{
	class FIosAds : public krtu::IAdsFormatsBridge
	{
	public:
		explicit FIosAds(std::map<std::string, std::string> InUnits) : Units(std::move(InUnits)) {}

		std::string network() override
		{
			return "ADMOB";
		}

		std::vector<std::string> formats() override
		{
			return {"FULLSCREEN", "REWARDED", "APP_OPEN", "BANNER"};
		}

		krtu::AdShow showAppOpen(const std::string& Placement, const std::optional<std::string>& AdUnit, bool NonPersonalized) override
		{
			const std::string Unit = UnitFor(Placement, AdUnit);
			if (Unit.empty()) return Failed("no ad unit for the placement");
			if (!Start()) return Failed("consent");
			__block GADAppOpenAd* Ad = nil;
			__block std::string LoadFailure;
			dispatch_semaphore_t Loaded = dispatch_semaphore_create(0);
			NSString* Id = Ns(Unit);
			OnMain(^{
				[GADAppOpenAd loadWithAdUnitID:Id request:RequestFor(NonPersonalized) completionHandler:^(GADAppOpenAd* Made, NSError* Error) {
					Ad = Made;
					if (Error != nil) LoadFailure = "load failed: " + Std(Error.localizedDescription);
					dispatch_semaphore_signal(Loaded);
				}];
			});
			dispatch_semaphore_wait(Loaded, dispatch_time(DISPATCH_TIME_NOW, 20 * NSEC_PER_SEC));
			if (Ad == nil) return Failed(LoadFailure.empty() ? "no fill in time" : LoadFailure);
			KrtuAdDelegate* Delegate = [[KrtuAdDelegate alloc] init];
			Delegate.Done = dispatch_semaphore_create(0);
			Ad.fullScreenContentDelegate = Delegate;
			OnMain(^{ [Ad presentFromRootViewController:TopController()]; });
			dispatch_semaphore_wait(Delegate.Done, dispatch_time(DISPATCH_TIME_NOW, 600 * NSEC_PER_SEC));
			return krtu::AdShow{Delegate.Shown ? krtu::AdShowKind::Shown : krtu::AdShowKind::Failed, Std(Delegate.Reason)};
		}

		krtu::AdShow showBanner(const std::string& Placement, const std::optional<std::string>& AdUnit, krtu::BannerPosition Position, bool NonPersonalized) override
		{
			const std::string Unit = UnitFor(Placement, AdUnit);
			if (Unit.empty()) return Failed("no ad unit for the placement");
			if (!Start()) return Failed("consent");
			KrtuBanner* Made = [[KrtuBanner alloc] init];
			Made.Position = Position == krtu::BannerPosition::Top ? @"top" : @"bottom";
			Made.NonPersonalized = NonPersonalized;
			Made.Loaded = dispatch_semaphore_create(0);
			NSString* Key = Ns(Placement);
			NSString* Id = Ns(Unit);
			OnMainAndWait(^{
				KrtuBanner* Old = Banners()[Key];
				if (Old != nil)
				{
					// The replaced banner's counted impressions are still owed to the player's report.
					Made.Impressions = Old.Impressions;
					Remove(Old);
				}
				Made.View = [[GADBannerView alloc] initWithAdSize:BannerSize()];
				Made.View.adUnitID = Id;
				Made.View.rootViewController = TopController();
				Made.View.delegate = Made;
				Banners()[Key] = Made;
				Place(Made);
				[Made.View loadRequest:RequestFor(NonPersonalized)];
			});
			const long Timeout = dispatch_semaphore_wait(Made.Loaded, dispatch_time(DISPATCH_TIME_NOW, 20 * NSEC_PER_SEC));
			if (Timeout != 0 || Made.Failure.length > 0)
			{
				// Only this call's own banner goes: a newer call for the placement has replaced it by now and keeps its own.
				OnMainAndWait(^{
					Remove(Made);
					if (Banners()[Key] == Made) [Banners() removeObjectForKey:Key];
				});
				return Failed(Timeout != 0 ? "no fill in time" : Std(Made.Failure));
			}
			return krtu::AdShow{krtu::AdShowKind::Shown, ""};
		}

		bool hideBanner(const std::string& Placement) override
		{
			__block bool Done = false;
			NSString* Key = Ns(Placement);
			OnMainAndWait(^{
				KrtuBanner* Found = Banners()[Key];
				if (Found != nil) { Found.View.hidden = YES; Done = true; }
			});
			return Done;
		}

		bool destroyBanner(const std::string& Placement) override
		{
			__block bool Done = false;
			NSString* Key = Ns(Placement);
			OnMainAndWait(^{
				KrtuBanner* Found = Banners()[Key];
				if (Found != nil) { Remove(Found); Done = true; }
			});
			return Done;
		}

		void relayoutBanners() override
		{
			OnMainAndWait(^{
				for (KrtuBanner* Found in Banners().allValues)
				{
					if (Found.View.superview == nil) continue;
					Found.View.adSize = BannerSize();
					[Found.View loadRequest:RequestFor(Found.NonPersonalized)];
				}
			});
		}

		int takeBannerImpressions(const std::string& Placement) override
		{
			__block int Taken = 0;
			NSString* Key = Ns(Placement);
			OnMainAndWait(^{
				KrtuBanner* Found = Banners()[Key];
				if (Found != nil) { Taken = static_cast<int>(Found.Impressions); Found.Impressions = 0; }
			});
			return Taken;
		}

		krtu::AdConsent consent() override
		{
			return ConsentOf(UMPConsentInformation.sharedInstance.consentStatus);
		}

		krtu::AdConsent requestConsent() override
		{
			dispatch_semaphore_t Semaphore = dispatch_semaphore_create(0);
			OnMain(^{
				UMPRequestParameters* Parameters = [[UMPRequestParameters alloc] init];
				[UMPConsentInformation.sharedInstance requestConsentInfoUpdateWithParameters:Parameters
					completionHandler:^(NSError*) {
						[UMPConsentForm loadAndPresentIfRequiredFromViewController:TopController() completionHandler:^(NSError*) { dispatch_semaphore_signal(Semaphore); }];
					}];
			});
			dispatch_semaphore_wait(Semaphore, dispatch_time(DISPATCH_TIME_NOW, 180 * NSEC_PER_SEC));
			return consent();
		}

		bool privacyOptionsRequired() override
		{
			return UMPConsentInformation.sharedInstance.privacyOptionsRequirementStatus == UMPPrivacyOptionsRequirementStatusRequired;
		}

		bool showPrivacyOptions() override
		{
			__block bool Shown = false;
			dispatch_semaphore_t Semaphore = dispatch_semaphore_create(0);
			OnMain(^{
				[UMPConsentForm presentPrivacyOptionsFormFromViewController:TopController() completionHandler:^(NSError* FormError) {
					Shown = FormError == nil;
					dispatch_semaphore_signal(Semaphore);
				}];
			});
			dispatch_semaphore_wait(Semaphore, dispatch_time(DISPATCH_TIME_NOW, 180 * NSEC_PER_SEC));
			return Shown;
		}

		krtu::AdShow showInterstitial(const std::string& Placement, const std::optional<std::string>& AdUnit, bool NonPersonalized) override
		{
			const std::string Unit = UnitFor(Placement, AdUnit);
			if (Unit.empty()) return Failed("no ad unit for the placement");
			if (!Start()) return Failed("consent");
			__block GADInterstitialAd* Ad = nil;
			__block std::string LoadFailure;
			dispatch_semaphore_t Loaded = dispatch_semaphore_create(0);
			NSString* Id = Ns(Unit);
			OnMain(^{
				[GADInterstitialAd loadWithAdUnitID:Id request:RequestFor(NonPersonalized) completionHandler:^(GADInterstitialAd* Made, NSError* Error) {
					Ad = Made;
					if (Error != nil) LoadFailure = "load failed: " + Std(Error.localizedDescription);
					dispatch_semaphore_signal(Loaded);
				}];
			});
			dispatch_semaphore_wait(Loaded, dispatch_time(DISPATCH_TIME_NOW, 20 * NSEC_PER_SEC));
			if (Ad == nil) return Failed(LoadFailure.empty() ? "no fill in time" : LoadFailure);
			KrtuAdDelegate* Delegate = [[KrtuAdDelegate alloc] init];
			Delegate.Done = dispatch_semaphore_create(0);
			Ad.fullScreenContentDelegate = Delegate;
			OnMain(^{ [Ad presentFromRootViewController:TopController()]; });
			dispatch_semaphore_wait(Delegate.Done, dispatch_time(DISPATCH_TIME_NOW, 600 * NSEC_PER_SEC));
			return krtu::AdShow{Delegate.Shown ? krtu::AdShowKind::Shown : krtu::AdShowKind::Failed, Std(Delegate.Reason)};
		}

		krtu::AdShow showRewarded(const std::string& Placement, const std::optional<std::string>& AdUnit, const std::string& CustomData, const std::string& UserId, bool NonPersonalized) override
		{
			// The ticket's unit is the one the network's verified callback is matched with; the settings' unit only serves a ticket that named none.
			const std::string Unit = UnitFor(Placement, AdUnit);
			if (Unit.empty()) return Failed("no ad unit for the placement");
			if (!Start()) return Failed("consent");
			__block GADRewardedAd* Ad = nil;
			__block std::string LoadFailure;
			dispatch_semaphore_t Loaded = dispatch_semaphore_create(0);
			NSString* Id = Ns(Unit);
			OnMain(^{
				[GADRewardedAd loadWithAdUnitID:Id request:RequestFor(NonPersonalized) completionHandler:^(GADRewardedAd* Made, NSError* Error) {
					Ad = Made;
					if (Error != nil) LoadFailure = "load failed: " + Std(Error.localizedDescription);
					dispatch_semaphore_signal(Loaded);
				}];
			});
			dispatch_semaphore_wait(Loaded, dispatch_time(DISPATCH_TIME_NOW, 20 * NSEC_PER_SEC));
			if (Ad == nil) return Failed(LoadFailure.empty() ? "no fill in time" : LoadFailure);
			GADServerSideVerificationOptions* Options = [[GADServerSideVerificationOptions alloc] init];
			Options.userIdentifier = Ns(UserId);
			Options.customRewardString = Ns(CustomData);
			Ad.serverSideVerificationOptions = Options;
			KrtuAdDelegate* Delegate = [[KrtuAdDelegate alloc] init];
			Delegate.Done = dispatch_semaphore_create(0);
			Ad.fullScreenContentDelegate = Delegate;
			OnMain(^{ [Ad presentFromRootViewController:TopController() userDidEarnRewardHandler:^{}]; });
			dispatch_semaphore_wait(Delegate.Done, dispatch_time(DISPATCH_TIME_NOW, 600 * NSEC_PER_SEC));
			return krtu::AdShow{Delegate.Shown ? krtu::AdShowKind::Shown : krtu::AdShowKind::Failed, Std(Delegate.Reason)};
		}

	private:
		static krtu::AdConsent ConsentOf(UMPConsentStatus Status)
		{
			switch (Status)
			{
				case UMPConsentStatusRequired: return krtu::AdConsent::Required;
				case UMPConsentStatusObtained: return krtu::AdConsent::Obtained;
				case UMPConsentStatusNotRequired: return krtu::AdConsent::NotRequired;
				default: return krtu::AdConsent::Unknown;
			}
		}

		static krtu::AdShow Failed(const std::string& Reason)
		{
			return krtu::AdShow{krtu::AdShowKind::Failed, Reason};
		}

		/** The unit the server named for the session's platform wins; the settings' unit is the fallback. */
		std::string UnitFor(const std::string& Placement, const std::optional<std::string>& ServerUnit) const
		{
			if (ServerUnit && !ServerUnit->empty()) return *ServerUnit;
			const auto Found = Units.find(Placement);
			return Found == Units.end() ? std::string() : Found->second;
		}

		static NSMutableDictionary<NSString*, KrtuBanner*>* Banners()
		{
			static NSMutableDictionary* Live;
			static dispatch_once_t Once;
			dispatch_once(&Once, ^{ Live = [NSMutableDictionary dictionary]; });
			return Live;
		}

		static void Place(KrtuBanner* Banner)
		{
			UIView* Root = TopController().view;
			Banner.View.translatesAutoresizingMaskIntoConstraints = NO;
			if (Banner.View.superview == nil) [Root addSubview:Banner.View];
			[Banner.View.centerXAnchor constraintEqualToAnchor:Root.centerXAnchor].active = YES;
			if ([Banner.Position isEqualToString:@"top"]) [Banner.View.topAnchor constraintEqualToAnchor:Root.safeAreaLayoutGuide.topAnchor].active = YES;
			else [Banner.View.bottomAnchor constraintEqualToAnchor:Root.safeAreaLayoutGuide.bottomAnchor].active = YES;
		}

		static void Remove(KrtuBanner* Banner)
		{
			[Banner.View removeFromSuperview];
			Banner.View.delegate = nil;
		}

		/** The network starts once, after the player's consent allows ad requests. */
		static bool Start()
		{
			if (!UMPConsentInformation.sharedInstance.canRequestAds)
			{
				return false;
			}
			static dispatch_once_t Once;
			dispatch_once(&Once, ^{ [GADMobileAds.sharedInstance startWithCompletionHandler:nil]; });
			return true;
		}

		/// Placement name to ad unit id: what a placement is shown with when the server named no unit.
		std::map<std::string, std::string> Units;
	};
#ifdef KRTU_MOBILE_DEVICE_PROOF
	/**
	 * App Attest: the device key this install proves with (its id kept in the app's defaults), attested once, then asserted. An assertion
	 * the service refuses for the key drops it, so the next proof attests a new key. The client data hash is the SHA-256 of the challenge.
	 */
	class FIosDeviceProof : public krtu::IDeviceProofBridge
	{
	public:
		std::optional<std::string> keyId(const krtu::CancelToken&) override
		{
			NSString* Key = [NSUserDefaults.standardUserDefaults stringForKey:KeyName()];
			return Key == nil ? std::nullopt : std::optional<std::string>(Std(Key));
		}

		krtu::Json prove(const std::string& Challenge, std::optional<bool> KeyKnown, const krtu::CancelToken& Cancel) override
		{
			DCAppAttestService* Service = DCAppAttestService.sharedService;
			if (!Service.isSupported)
			{
				throw krtu::Error("licence_proof_unavailable", "App Attest is not supported on this device.");
			}
			const std::string Hash = krtu::sha256(Challenge);
			NSData* ClientDataHash = [NSData dataWithBytes:Hash.data() length:Hash.size()];
			const std::optional<std::string> Known = KeyKnown == std::optional<bool>(true) ? keyId(Cancel) : std::nullopt;
			if (Known)
			{
				NSData* Assertion = Wait(^(void (^Done)(NSData*)) {
					[Service generateAssertion:[NSString stringWithUTF8String:Known->c_str()] clientDataHash:ClientDataHash completionHandler:^(NSData* Made, NSError* Error) {
						if (Error != nil && Error.code == DCErrorInvalidKey) [NSUserDefaults.standardUserDefaults removeObjectForKey:KeyName()];
						Done(Error == nil ? Made : nil);
					}];
				});
				return krtu::Json::object({{"keyId", *Known}, {"assertion", Std([Assertion base64EncodedStringWithOptions:0])}});
			}
			__block NSString* NewKey = nil;
			NSData* Attestation = Wait(^(void (^Done)(NSData*)) {
				[Service generateKeyWithCompletionHandler:^(NSString* Key, NSError* KeyError) {
					if (KeyError != nil || Key == nil)
					{
						Done(nil);
						return;
					}
					[Service attestKey:Key clientDataHash:ClientDataHash completionHandler:^(NSData* Made, NSError* Error) {
						if (Error == nil && Made != nil) NewKey = Key;
						Done(Error == nil ? Made : nil);
					}];
				}];
			});
			[NSUserDefaults.standardUserDefaults setObject:NewKey forKey:KeyName()];
			return krtu::Json::object({{"keyId", Std(NewKey)}, {"attestation", Std([Attestation base64EncodedStringWithOptions:0])}});
		}

	private:
		static NSString* KeyName() { return @"krtu.appAttest.keyId"; }

		/** Runs one App Attest call on this SDK thread, waiting at most 30 seconds; no answer is no proof. */
		static NSData* Wait(void (^Start)(void (^Done)(NSData*)))
		{
			dispatch_semaphore_t Semaphore = dispatch_semaphore_create(0);
			__block NSData* Answer = nil;
			Start(^(NSData* Made) {
				Answer = Made;
				dispatch_semaphore_signal(Semaphore);
			});
			dispatch_semaphore_wait(Semaphore, dispatch_time(DISPATCH_TIME_NOW, 30 * NSEC_PER_SEC));
			if (Answer == nil)
			{
				throw krtu::Error("licence_proof_unavailable", "App Attest gave no proof.");
			}
			return Answer;
		}
	};
#endif
}
#endif

namespace KrtuworksMobile
{
	FKrtuworksMobileBridges MakeBridges(const UKrtuworksMobileSettings& Settings)
	{
		FKrtuworksMobileBridges Bridges;
#ifdef KRTU_MOBILE_STORE
		if (Settings.bStore)
		{
			Bridges.Store = std::make_shared<FIosStore>();
		}
#endif
		if (Settings.bGameIdentity)
		{
			Bridges.Identity = std::make_shared<FIosIdentity>();
		}
#ifdef KRTU_MOBILE_ADS
		if (Settings.bAds)
		{
			Bridges.Ads.push_back(std::make_shared<FIosAds>(Settings.IosAdUnits.Fallback()));
		}
#endif
#ifdef KRTU_MOBILE_DEVICE_PROOF
		if (Settings.bDeviceProof)
		{
			Bridges.DeviceProof = std::make_shared<FIosDeviceProof>();
		}
#endif
		return Bridges;
	}
}
