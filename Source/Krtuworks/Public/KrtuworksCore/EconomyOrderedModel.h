#pragma once

#include <optional>
#include <string>
#include <vector>

#include "KrtuworksCore/Export.h"

namespace krtu
{
/// What the player may choose once the extra days of an ordered order passed (Client::orderedChoices lists them all).
namespace OrderedChoice
{
constexpr const char* Wait = "WAIT";
constexpr const char* Refund = "REFUND";
}  // namespace OrderedChoice

/// The records of the store's refund sheet a game reports; the game opens the sheet itself (Client::refundPageEvents lists them all).
namespace RefundPageEvent
{
constexpr const char* Opened = "OPENED";
constexpr const char* Submitted = "SUBMITTED";
constexpr const char* Canceled = "CANCELED";
}  // namespace RefundPageEvent

/// Where the player asks the store for the money, for a store where the server cannot refund.
struct KRTU_API OrderedRefundPage
{
    std::string way;
    std::optional<std::string> pageUrl;
};

/// A product prepared by hand after it is paid. The axes (`payment`, `right`, `preparation`, `stage`, `publish`) hold the server's own
/// words: a value this SDK does not know stays as the server sent it.
struct KRTU_API OrderedOrder
{
    std::string id;
    std::string purchaseId;
    /// Set on the list; the answers of a choice, a consent and a page record leave them out.
    std::optional<std::string> appId;
    std::optional<std::string> environment;
    std::string productKey;
    std::string payment;
    std::string right;
    std::string preparation;
    std::optional<std::string> stage;
    std::string publish;
    /// The day (YYYY-MM-DD) the order is promised by; the extra days once the promise is missed.
    std::optional<std::string> readyOn;
    std::optional<std::string> estimatedReady;
    std::optional<std::string> choice;
    /// What the player may choose now; empty when nothing is open.
    std::vector<std::string> choices;
    std::optional<OrderedRefundPage> refundPage;
    /// Whether the player allowed the store to be told the order was not delivered; nothing where the store does not ask.
    std::optional<bool> refundConsent;
    std::optional<std::string> rejectReason;
};

/// The answer of a choice or a consent: whether it changed the order, and the order as it is now.
struct KRTU_API OrderedChange
{
    bool changed = false;
    OrderedOrder order;
};
}  // namespace krtu
