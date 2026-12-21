// The client's calls about money and attention: the economy, purchases, the phone's store and the ads. Each forwards to
// a part (see Client.cpp).
#include "ClientImpl.h"

namespace krtu
{
EconomyInventory Client::economyInventory()
{
    return impl_->s.economy.inventory();
}

std::optional<EconomyInventory> Client::economyKeptInventory()
{
    return impl_->s.economy.keptInventory();
}

void Client::setEconomyChangedHandler(std::function<void(const EconomyInventory&)> handler)
{
    impl_->s.handlers.economyChanged.set(std::move(handler));
}

EconomyCatalog Client::economyCatalog()
{
    return impl_->s.economy.catalog();
}

PurchaseResult Client::purchase(const std::string& productKey, const std::string& offerId, const std::optional<std::string>& language)
{
    return impl_->s.purchases.purchase(productKey, offerId, language);
}

Purchase Client::startPurchase(const std::string& productKey, const std::string& offerId, const std::string& requestId, const std::optional<std::string>& language)
{
    return impl_->s.economy.startPurchase(productKey, offerId, requestId, language);
}

Purchase Client::sendAuthorization(const std::string& purchaseId, const std::string& steamOrderId, bool authorized)
{
    return impl_->s.economy.sendAuthorization(purchaseId, steamOrderId, authorized);
}

Purchase Client::syncPurchase(const std::string& purchaseId)
{
    return impl_->s.purchases.sync(purchaseId);
}

Purchase Client::cancelPurchase(const std::string& purchaseId)
{
    return impl_->s.economy.cancelPurchase(purchaseId);
}

Purchase Client::getPurchase(const std::string& purchaseId)
{
    return impl_->s.economy.purchaseById(purchaseId);
}

std::vector<Purchase> Client::purchases(int limit)
{
    return impl_->s.economy.purchases(limit);
}

SlotFillResult Client::fillSlot(int index, const std::string& itemKey, const std::string& group)
{
    return impl_->s.economy.fillSlot(index, itemKey, group);
}

ItemBuyResult Client::buyItem(const std::string& itemKey, std::optional<int> qty)
{
    return impl_->s.economy.buyItem(itemKey, qty);
}

ItemConsumeResult Client::consume(const std::string& itemKey, int qty)
{
    return impl_->s.economy.consume(itemKey, qty);
}

std::vector<StoreProduct> Client::storeProducts()
{
    return impl_->s.purchases.storeProducts();
}

std::string Client::storeStorefront()
{
    return impl_->s.mobileStore.storefront();
}

Purchase Client::submitStoreProof(const std::string& purchaseId, const StoreProof& proof)
{
    return impl_->s.mobileStore.submitProof(purchaseId, proof);
}

std::vector<StoreRestoreEntry> Client::restoreStorePurchases()
{
    return impl_->s.mobileStore.restore();
}

Purchase Client::beginStoreRefundRequest(const std::string& purchaseId)
{
    return impl_->s.mobileStore.beginRefundRequest(purchaseId);
}

void Client::setDuplicatePurchaseHandler(std::function<void(const Purchase&)> handler)
{
    auto& s = impl_->s;
    if (!handler)
    {
        s.mobileStore.setDuplicateHandler(nullptr);
        return;
    }
    s.mobileStore.setDuplicateHandler([&s, handler = std::move(handler)](const std::string& owner, const Purchase& purchase) {
        s.handlers.tellAbout(owner, [&handler, &purchase] { handler(purchase); });
    });
}

AdsStatus Client::adsStatus()
{
    return impl_->s.mobileAds.status();
}

AdTicket Client::adsTicket(const std::string& ticketId)
{
    return impl_->s.mobileAds.ticket(ticketId);
}

bool Client::adsPrivacyOptionsRequired()
{
    return impl_->s.mobileAds.privacyOptionsRequired();
}

bool Client::showAdsPrivacyOptions()
{
    return impl_->s.mobileAds.showPrivacyOptions();
}

AdResult Client::adsMoment(const std::string& placement, const std::string& momentId)
{
    return impl_->s.mobileAds.moment(placement, momentId);
}

AdResult Client::showRewardedAd(const std::string& placement)
{
    return impl_->s.mobileAds.showRewarded(placement);
}

AdResult Client::showBoostAd(const std::string& ticketId)
{
    return impl_->s.mobileAds.showBoost(ticketId);
}

std::vector<AdCapability> Client::adsCapabilities()
{
    return impl_->s.mobileAds.capabilities();
}

AdResult Client::adsAppOpen(const std::string& placement, AppOpenTrigger trigger)
{
    return impl_->s.mobileAds.appOpen(placement, trigger);
}

AdResult Client::showBannerAd(const std::string& placement, BannerPosition position)
{
    return impl_->s.mobileAds.showBanner(placement, position);
}

bool Client::hideBannerAd(const std::string& placement)
{
    return impl_->s.mobileAds.hideBanner(placement);
}

bool Client::destroyBannerAd(const std::string& placement)
{
    return impl_->s.mobileAds.destroyBanner(placement);
}

void Client::adsScreenSizeChanged()
{
    impl_->s.mobileAds.screenSizeChanged();
}

void Client::refreshBannerAds()
{
    impl_->s.mobileAds.refreshBanners();
}

void Client::setAdsAppOpenTimes(std::chrono::milliseconds cooldown, std::chrono::milliseconds quiet)
{
    impl_->s.mobileAds.setAppOpenTimes(cooldown, quiet);
}
}  // namespace krtu
