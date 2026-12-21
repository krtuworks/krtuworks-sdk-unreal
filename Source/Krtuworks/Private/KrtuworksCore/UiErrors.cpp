#include "KrtuworksCore/Ui.h"

#include "Infrastructure.h"

namespace krtu
{
ErrorScreen errorScreen(const Error& err, const UiTexts& texts, const std::string& locale, int utcOffsetMinutes)
{
    const std::string& code = err.code();
    if (code == "network_error") return {textFor(texts, "error.offline"), true};
    if (code == "sanctioned")
    {
        const std::string reason = err.details().getString("reason").value_or("");
        std::string message = reason.empty() ? textFor(texts, "error.banned") : textFor(texts, "error.bannedReason", {{"reason", reason}});
        const auto endsAt = err.details().getString("endsAt");
        const auto endsAtMs = endsAt ? detail::parseTimeMs(*endsAt) : std::nullopt;
        if (endsAtMs) message += " " + textFor(texts, "error.bannedUntil", {{"date", longDate(*endsAtMs, utcOffsetMinutes, locale, texts)}});
        return {message, false};
    }
    if (code == "account_deletion_pending") return {textFor(texts, "error.deletionPending"), false};
    if (code == "account_deleted") return {textFor(texts, "error.deleted"), false};
    if (code == "device_key_refused") return {textFor(texts, "error.keyRefused"), true};
    if (code == "guest_limit" || code == "guest_capacity") return {textFor(texts, "error.busy"), true};
    if (code == "app_suspended" || code == "maintenance") return {textFor(texts, "error.maintenance"), true};
    if (code == "access_denied" || code == "cancelled") return {textFor(texts, "error.cancelled"), true};
    return {textFor(texts, err.status() == 0 ? "error.offline" : "error.generic"), true};
}

ErrorScreen errorScreen(const UiTexts& texts)
{
    return {textFor(texts, "error.generic"), true};
}
}  // namespace krtu
