#include "AnnouncementsWire.h"

#include "AnnouncementsParse.h"

namespace krtu::detail
{
AnnouncementsWire::AnnouncementsWire(const Resolved& opts, std::function<std::optional<std::string>()> session) : opts_(opts), session_(std::move(session)) {}

std::optional<std::string> AnnouncementsWire::locale() const
{
    if (opts_.locale && ann::localeTag(*opts_.locale)) return opts_.locale;
    return std::nullopt;
}

Json AnnouncementsWire::stamp(Json body) const
{
    if (const auto tag = locale()) body["locale"] = *tag;
    if (const auto id = session()) body["session"] = *id;
    return body;
}
}  // namespace krtu::detail
