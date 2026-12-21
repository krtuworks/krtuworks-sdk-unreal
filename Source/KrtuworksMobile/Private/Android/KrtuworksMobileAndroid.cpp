// Android: the store, ads and game identity bridges over the Java helpers in Java/ (Play Billing, Mobile Ads with the
// user messaging platform, Play Games v2). Every Java helper blocks and answers JSON text; the SDK calls the bridges from
// its own threads, never from the game or UI thread.
#include "KrtuworksMobilePlatform.h"

#include "Android/AndroidApplication.h"
#include "Android/AndroidJNI.h"
#include "KrtuworksCore/Error.h"
#include "KrtuworksCore/Json.h"
#include "KrtuworksMobileSettings.h"

#include <initializer_list>
#include <map>
#include <mutex>
#include <string>
#include <vector>

namespace
{
	jclass ClassOf(const char* Name)
	{
		static std::mutex Lock;
		static std::map<std::string, jclass> Known;
		std::lock_guard<std::mutex> Guard(Lock);
		auto Found = Known.find(Name);
		if (Found == Known.end())
		{
			Found = Known.emplace(Name, FAndroidApplication::FindJavaClassGlobalRef((std::string("com/krtuworks/sdk/mobile/") + Name).c_str())).first;
		}
		return Found->second;
	}

	/** A static helper taking Strings and answering a String; a Java exception is a store/ads/identity failure, never a crash. */
	std::string CallJava(const char* Class, const char* Method, std::initializer_list<std::string> Arguments)
	{
		JNIEnv* Env = FAndroidApplication::GetJavaEnv();
		std::string Signature = "(";
		for (std::size_t I = 0; I < Arguments.size(); ++I)
		{
			Signature += "Ljava/lang/String;";
		}
		Signature += ")Ljava/lang/String;";
		jclass Java = ClassOf(Class);
		const jmethodID Id = Java == nullptr ? nullptr : Env->GetStaticMethodID(Java, Method, Signature.c_str());
		if (Id == nullptr)
		{
			Env->ExceptionClear();
			throw krtu::Error("bridge_unavailable", std::string("The Java helper ") + Class + "." + Method + " is not in the app.");
		}
		std::vector<jvalue> Values;
		for (const std::string& Argument : Arguments)
		{
			jvalue Value;
			Value.l = Env->NewStringUTF(Argument.c_str());
			Values.push_back(Value);
		}
		jstring Answer = static_cast<jstring>(Env->CallStaticObjectMethodA(Java, Id, Values.data()));
		for (const jvalue& Value : Values)
		{
			Env->DeleteLocalRef(Value.l);
		}
		if (Env->ExceptionCheck())
		{
			Env->ExceptionClear();
			throw krtu::Error("bridge_failed", std::string("The Java helper ") + Class + "." + Method + " threw.");
		}
		if (Answer == nullptr)
		{
			return std::string();
		}
		const char* Chars = Env->GetStringUTFChars(Answer, nullptr);
		std::string Text(Chars);
		Env->ReleaseStringUTFChars(Answer, Chars);
		Env->DeleteLocalRef(Answer);
		return Text;
	}

	krtu::Json Parsed(const std::string& Text)
	{
		const std::optional<krtu::Json> Json = krtu::Json::parse(Text);
		if (!Json || !Json->isObject())
		{
			throw krtu::Error("bridge_failed", "The Java helper's answer is not a JSON object.");
		}
		if (const std::optional<std::string> Failure = Json->getString("error"))
		{
			throw krtu::Error(*Failure, "The store did not answer.");
		}
		return *Json;
	}

	/// Google's own proof for the server: the product and the purchase token.
	krtu::StoreProof ProofOf(const krtu::Json& Json)
	{
		const std::string Store = Json.getString("store").value_or("GOOGLE_PLAY");
		const std::string ProductId = Json.getString("productId").value_or("");
		return krtu::StoreProof{Store, Json.getString("transactionId").value_or(""), ProductId,
			krtu::Json::object({{"store", Store}, {"productId", ProductId}, {"purchaseToken", Json.getString("payload").value_or("")}})};
	}

	std::vector<krtu::StoreProof> ProofsOf(const krtu::Json& Answer)
	{
		std::vector<krtu::StoreProof> Out;
		const krtu::Json& List = Answer["proofs"];
		if (List.isArray())
		{
			for (const krtu::Json& Item : List.items())
			{
				Out.push_back(ProofOf(Item));
			}
		}
		return Out;
	}

	class FAndroidStore : public krtu::IMobileStoreBridge
	{
	public:
		std::string storefront() override
		{
			return Parsed(CallJava("KrtuworksBilling", "storefront", {})).getString("country").value_or("");
		}

		bool appFinishes() override
		{
			// The server acknowledges the Google purchase it granted; the app finishes nothing.
			return false;
		}

		static const krtu::Json& OfferOf(const krtu::StoreSku& Sku)
		{
			static const krtu::Json None;
			return Sku.extras ? (*Sku.extras)["offer"] : None;
		}

		static const krtu::Json& ReplaceOf(const krtu::StoreSku& Sku)
		{
			static const krtu::Json None;
			return Sku.extras ? (*Sku.extras)["replace"] : None;
		}

		/// What Play opens or prices a product with: its type and, for a subscription, the base plan and offer (no offer id = the base plan's own).
		static krtu::Json SpecOf(const krtu::StoreSku& Sku, bool ForPurchase)
		{
			const krtu::Json& Offer = OfferOf(Sku);
			const bool Subscription = Sku.subscription || Offer.isObject();
			krtu::Json Spec = krtu::Json::object({{"type", Subscription ? "SUBS" : "INAPP"}});
			if (Subscription && Offer.isObject())
			{
				Spec["basePlanId"] = Offer.getString("basePlanId").value_or("");
				const std::optional<std::string> OfferId = Offer.getString("offerId");
				Spec["offerId"] = OfferId ? krtu::Json(*OfferId) : krtu::Json();
				const krtu::Json& Replace = ReplaceOf(Sku);
				if (ForPurchase && Replace.isObject())
				{
					Spec["replace"] = krtu::Json::object({{"productId", Replace.getString("productId").value_or("")}, {"mode", Replace.getString("mode").value_or("")}, {"tokenHashes", Replace["tokenHashes"].isArray() ? Replace["tokenHashes"] : krtu::Json::array()}, {"accountTokens", Replace["accountTokens"].isArray() ? Replace["accountTokens"] : krtu::Json::array()}, {"accountTokensComplete", krtu::Json(Replace["accountTokensComplete"].isBool() && Replace["accountTokensComplete"].asBool())}});
				}
			}
			return Spec;
		}

		/// A replacement this bridge cannot do exactly as named is never bought as a plain second subscription.
		static std::optional<std::string> Refusal(const krtu::StoreSku& Sku)
		{
			const krtu::Json& Replace = ReplaceOf(Sku);
			if (!Replace.isObject()) return std::nullopt;
			if (!OfferOf(Sku).isObject()) return std::string("A replacement names no subscription offer to buy.");
			const std::string Mode = Replace.getString("mode").value_or("");
			if (Replace.getString("productId").value_or("").empty()) return std::string("A replacement names no subscription to replace.");
			if (Mode != "CHARGE_FULL_PRICE" && Mode != "DEFERRED") return "Unknown replacement mode " + Mode + ".";
			const krtu::Json& Hashes = Replace["tokenHashes"];
			if (!Hashes.isArray() || Hashes.items().empty()) return std::string("A replacement names no purchase token of the subscription to replace.");
			for (const krtu::Json& Hash : Hashes.items())
			{
				if (!Hash.isString()) return std::string("A replacement names no purchase token of the subscription to replace.");
			}
			return std::nullopt;
		}

		std::vector<krtu::StoreProduct> listProducts(const std::vector<krtu::StoreSku>& Skus) override
		{
			krtu::Json List = krtu::Json::array();
			for (const krtu::StoreSku& Sku : Skus)
			{
				krtu::Json Entry = SpecOf(Sku, false);
				Entry["id"] = Sku.id;
				List.push(Entry);
			}
			std::vector<krtu::StoreProduct> Out;
			const krtu::Json Answer = Parsed(CallJava("KrtuworksBilling", "listProducts", {List.dump()}));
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
			if (const std::optional<std::string> Refused = Refusal(Sku))
			{
				krtu::StorePurchase Failed;
				Failed.reason = *Refused;
				return Failed;
			}
			const krtu::Json Answer = Parsed(CallJava("KrtuworksBilling", "purchase", {Sku.id, AccountToken, SpecOf(Sku, true).dump()}));
			const std::string Kind = Answer.getString("kind").value_or("failed");
			krtu::StorePurchase Result;
			Result.reason = Answer.getString("reason").value_or("");
			Result.code = Answer.getString("code");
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
			return ProofsOf(Parsed(CallJava("KrtuworksBilling", "listUnfinished", {})));
		}

		std::vector<krtu::StoreProof> listHistory() override
		{
			return ProofsOf(Parsed(CallJava("KrtuworksBilling", "listHistory", {})));
		}

		void finish(const krtu::StoreProof&, const krtu::ServerGrantReceipt&) override
		{
			// Nothing to do: the server acknowledges the Google purchase it granted, and Play then stops listing it as unfinished.
		}

		krtu::StoreRefundStatus beginRefundRequest(const std::string&) override
		{
			// Play has no refund request inside the app: refunds go through the Play Store.
			return krtu::StoreRefundStatus::Success;
		}
	};

	class FAndroidAds : public krtu::IAdsFormatsBridge
	{
	public:
		explicit FAndroidAds(std::map<std::string, std::string> InUnits) : Units(std::move(InUnits)) {}

		krtu::AdConsent consent() override
		{
			return ConsentOf(CallJava("KrtuworksAds", "consent", {}));
		}

		krtu::AdConsent requestConsent() override
		{
			return ConsentOf(CallJava("KrtuworksAds", "requestConsent", {}));
		}

		bool privacyOptionsRequired() override
		{
			return ValueOf(CallJava("KrtuworksAds", "privacyOptionsRequired", {}));
		}

		bool showPrivacyOptions() override
		{
			return ValueOf(CallJava("KrtuworksAds", "showPrivacyOptions", {}));
		}

		krtu::AdShow showInterstitial(const std::string& Placement, const std::optional<std::string>& AdUnit, bool NonPersonalized) override
		{
			const std::string Unit = UnitFor(Placement, AdUnit);
			if (Unit.empty()) return NoUnit();
			return ShowOf(CallJava("KrtuworksAds", "showInterstitial", {Unit, NonPersonalized ? "1" : "0"}));
		}

		krtu::AdShow showRewarded(const std::string& Placement, const std::optional<std::string>& AdUnit, const std::string& CustomData, const std::string& UserId, bool NonPersonalized) override
		{
			const std::string Unit = UnitFor(Placement, AdUnit);
			if (Unit.empty()) return NoUnit();
			return ShowOf(CallJava("KrtuworksAds", "showRewarded", {Unit, CustomData, UserId, NonPersonalized ? "1" : "0"}));
		}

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
			if (Unit.empty()) return NoUnit();
			return ShowOf(CallJava("KrtuworksAds", "showAppOpen", {Unit, NonPersonalized ? "1" : "0"}));
		}

		krtu::AdShow showBanner(const std::string& Placement, const std::optional<std::string>& AdUnit, krtu::BannerPosition Position, bool NonPersonalized) override
		{
			const std::string Unit = UnitFor(Placement, AdUnit);
			if (Unit.empty()) return NoUnit();
			return ShowOf(CallJava("KrtuworksAds", "showBanner", {Placement, Unit, Position == krtu::BannerPosition::Top ? "top" : "bottom", NonPersonalized ? "1" : "0"}));
		}

		bool hideBanner(const std::string& Placement) override
		{
			return ValueOf(CallJava("KrtuworksAds", "hideBanner", {Placement}));
		}

		bool destroyBanner(const std::string& Placement) override
		{
			return ValueOf(CallJava("KrtuworksAds", "destroyBanner", {Placement}));
		}

		void relayoutBanners() override
		{
			CallJava("KrtuworksAds", "relayoutBanners", {});
		}

		int takeBannerImpressions(const std::string& Placement) override
		{
			return static_cast<int>(Parsed(CallJava("KrtuworksAds", "takeBannerImpressions", {Placement})).getInt("value").value_or(0));
		}

	private:
		/// The unit the server named for the session's platform wins; the settings' unit is the fallback for a server that named none.
		std::string UnitFor(const std::string& Placement, const std::optional<std::string>& ServerUnit) const
		{
			if (ServerUnit && !ServerUnit->empty()) return *ServerUnit;
			const auto Found = Units.find(Placement);
			return Found == Units.end() ? std::string() : Found->second;
		}

		static krtu::AdShow NoUnit()
		{
			return krtu::AdShow{krtu::AdShowKind::Failed, "no ad unit for the placement"};
		}

		static krtu::AdConsent ConsentOf(const std::string& Text)
		{
			const std::string State = Parsed(Text).getString("state").value_or("");
			if (State == "required") return krtu::AdConsent::Required;
			if (State == "obtained") return krtu::AdConsent::Obtained;
			if (State == "not_required") return krtu::AdConsent::NotRequired;
			return krtu::AdConsent::Unknown;
		}

		static bool ValueOf(const std::string& Text)
		{
			return Parsed(Text).getBool("value") == std::optional<bool>(true);
		}

		static krtu::AdShow ShowOf(const std::string& Text)
		{
			const krtu::Json Answer = Parsed(Text);
			return krtu::AdShow{Answer.getBool("shown") == std::optional<bool>(true) ? krtu::AdShowKind::Shown : krtu::AdShowKind::Failed, Answer.getString("reason").value_or("")};
		}

		/// Placement name to ad unit id, for every format.
		std::map<std::string, std::string> Units;
	};

	class FAndroidIdentity : public krtu::IPlatformIdentityBridge
	{
	public:
		explicit FAndroidIdentity(std::string InServerClientId) : ServerClientId(std::move(InServerClientId))
		{
			// Play Games services start at launch and sign the player in on their own.
			CallJava("KrtuworksPlayGames", "start", {});
		}

		std::optional<krtu::PlatformIdentityProof> getProof(const krtu::CancelToken&) override
		{
			const std::optional<std::string> Code = Parsed(CallJava("KrtuworksPlayGames", "serverAuthCode", {ServerClientId})).getString("serverAuthCode");
			if (!Code)
			{
				return std::nullopt;
			}
			return krtu::PlatformIdentityProof{"PLAY_GAMES", "playGames", krtu::Json::object({{"serverAuthCode", *Code}})};
		}

	private:
		std::string ServerClientId;
	};

	/** Play Integrity: a standard request whose request hash is the server's challenge, for the Cloud project linked in the Play Console. */
	class FAndroidDeviceProof : public krtu::IDeviceProofBridge
	{
	public:
		explicit FAndroidDeviceProof(std::string InCloudProjectNumber) : CloudProjectNumber(std::move(InCloudProjectNumber)) {}

		std::optional<std::string> keyId(const krtu::CancelToken&) override { return std::nullopt; }

		krtu::Json prove(const std::string& Challenge, std::optional<bool>, const krtu::CancelToken&) override
		{
			const std::optional<std::string> Token = Parsed(CallJava("KrtuworksIntegrity", "token", {CloudProjectNumber, Challenge})).getString("token");
			if (!Token)
			{
				throw krtu::Error("licence_proof_unavailable", "Play Integrity gave no token.");
			}
			return krtu::Json::object({{"integrityToken", *Token}});
		}

	private:
		std::string CloudProjectNumber;
	};
}

namespace KrtuworksMobile
{
	FKrtuworksMobileBridges MakeBridges(const UKrtuworksMobileSettings& Settings)
	{
		FKrtuworksMobileBridges Bridges;
		if (Settings.bStore)
		{
			Bridges.Store = std::make_shared<FAndroidStore>();
		}
		if (Settings.bAds)
		{
			Bridges.Ads.push_back(std::make_shared<FAndroidAds>(Settings.AndroidAdUnits.Fallback()));
		}
		if (Settings.bGameIdentity)
		{
			Bridges.Identity = std::make_shared<FAndroidIdentity>(std::string(TCHAR_TO_UTF8(*Settings.PlayGamesServerClientId)));
		}
		if (Settings.bDeviceProof)
		{
			Bridges.DeviceProof = std::make_shared<FAndroidDeviceProof>(std::string(TCHAR_TO_UTF8(*Settings.PlayIntegrityCloudProjectNumber)));
		}
		return Bridges;
	}
}
