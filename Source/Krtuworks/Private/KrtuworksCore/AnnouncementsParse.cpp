#include "AnnouncementsParse.h"

#include <cctype>
#include <cstddef>

namespace krtu::detail::ann
{
std::string text(const Json& raw, std::string_view key)
{
    return raw.getString(key).value_or("");
}

int intOf(const Json& raw, std::string_view key, int fallback)
{
    const auto value = raw.getNumber(key);
    return value ? static_cast<int>(*value) : fallback;
}

bool truth(const Json& raw, std::string_view key)
{
    return raw.getBool(key) == std::optional<bool>(true);
}

bool localeTag(const std::string& tag)
{
    std::size_t i = 0;
    while (i < tag.size() && std::isalpha(static_cast<unsigned char>(tag[i]))) ++i;
    if (i < 2 || i > 3) return false;
    while (i < tag.size())
    {
        if (tag[i] != '-') return false;
        std::size_t start = ++i;
        while (i < tag.size() && std::isalnum(static_cast<unsigned char>(tag[i]))) ++i;
        if (i - start < 1 || i - start > 8) return false;
    }
    return true;
}

std::optional<AnnouncementItem> itemOf(const Json& raw)
{
    if (!raw.isObject()) return std::nullopt;
    AnnouncementItem item;
    item.id = text(raw, "id");
    item.ticket = text(raw, "ticket");
    if (item.id.empty() || item.ticket.empty()) return std::nullopt;
    item.title = text(raw, "title");
    item.body = text(raw, "body");
    item.locale = text(raw, "locale");
    const Json& image = raw["image"];
    if (image.isObject() && !text(image, "url").empty()) item.image = AnnouncementImage{text(image, "url"), intOf(image, "width", 0), intOf(image, "height", 0)};
    const Json& button = raw["button"];
    if (button.isObject())
    {
        const auto kind = text(button, "kind");
        if ((kind == "url" || kind == "deeplink") && !text(button, "target").empty()) item.button = AnnouncementButton{text(button, "label"), kind, text(button, "target")};
    }
    item.priority = intOf(raw, "priority", 0);
    item.startsAt = text(raw, "startsAt");
    item.endsAt = text(raw, "endsAt");
    item.inboxUntil = text(raw, "inboxUntil");
    item.buttonUntil = raw.getString("buttonUntil");
    item.repeatHours = intOf(raw, "repeatHours", 24);
    item.read = truth(raw, "read");
    item.closed = truth(raw, "closed");
    item.popupEnded = truth(raw, "popupEnded");
    return item;
}

std::optional<AnnouncementButton> buttonAt(const AnnouncementItem& item, std::int64_t nowMs)
{
    if (!item.button) return std::nullopt;
    const auto until = item.buttonUntil ? parseTimeMs(*item.buttonUntil) : std::nullopt;
    if (until && nowMs >= *until) return std::nullopt;
    return item.button;
}

std::vector<AnnouncementItem> copyItems(const Json& copy)
{
    std::vector<AnnouncementItem> items;
    for (const auto* list : {&copy["popup"]["pages"], &copy["inbox"]["items"]})
    {
        if (!list->isArray()) continue;
        for (const auto& raw : list->items())
        {
            if (auto item = itemOf(raw)) items.push_back(std::move(*item));
        }
    }
    return items;
}
}  // namespace krtu::detail::ann

namespace krtu
{
Json toJson(const AnnouncementItem& item)
{
    Json out = Json::object({{"id", item.id}, {"title", item.title}, {"body", item.body}, {"locale", item.locale}, {"image", nullptr}, {"button", nullptr},
        {"priority", item.priority}, {"startsAt", item.startsAt}, {"endsAt", item.endsAt}, {"inboxUntil", item.inboxUntil},
        {"buttonUntil", detail::orNull(item.buttonUntil)}, {"repeatHours", item.repeatHours}, {"ticket", item.ticket}, {"read", item.read},
        {"closed", item.closed}, {"popupEnded", item.popupEnded}});
    if (item.image) out["image"] = Json::object({{"url", item.image->url}, {"width", item.image->width}, {"height", item.image->height}});
    if (item.button) out["button"] = Json::object({{"label", item.button->label}, {"kind", item.button->kind}, {"target", item.button->target}});
    return out;
}

Json toJson(const AnnouncementPopup& popup)
{
    Json pages = Json::array();
    for (const auto& page : popup.pages) pages.push(toJson(page));
    return Json::object({{"pages", pages}, {"more", popup.more}, {"unreadCount", popup.unreadCount}});
}

Json toJson(const AnnouncementInbox& inbox)
{
    Json items = Json::array();
    for (const auto& item : inbox.items) items.push(toJson(item));
    return Json::object({{"items", items}, {"unreadCount", inbox.unreadCount}, {"stale", inbox.stale}});
}

Json toJson(const AnnouncementCheck& check)
{
    return Json::object({{"id", check.id}, {"surface", check.surface}, {"state", check.state}, {"item", check.item ? toJson(*check.item) : Json()}});
}
}  // namespace krtu
