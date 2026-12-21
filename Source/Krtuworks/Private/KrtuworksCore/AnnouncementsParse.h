#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "Infrastructure.h"
#include "KrtuworksCore/AnnouncementsTypes.h"

namespace krtu::detail
{
/// What one announcement was shown as: the impression the events of it name, and when.
struct AnnouncementView
{
    std::string impressionId;
    std::int64_t seenAt = 0;
};

/// Reading the server's shapes and the kept copy's.
namespace ann
{
std::string text(const Json& raw, std::string_view key);
int intOf(const Json& raw, std::string_view key, int fallback);
bool truth(const Json& raw, std::string_view key);
/// Whether `tag` is a locale tag the server takes: `^[A-Za-z]{2,3}(-[A-Za-z0-9]{1,8})*$`.
bool localeTag(const std::string& tag);
std::optional<AnnouncementItem> itemOf(const Json& raw);
std::optional<AnnouncementButton> buttonAt(const AnnouncementItem& item, std::int64_t nowMs);
/// The announcements a kept copy holds, popup pages first, then the inbox's.
std::vector<AnnouncementItem> copyItems(const Json& copy);
}  // namespace ann
}  // namespace krtu::detail
