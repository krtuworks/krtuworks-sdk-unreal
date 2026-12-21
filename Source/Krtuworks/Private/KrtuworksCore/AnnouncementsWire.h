#pragma once

#include <functional>
#include <optional>
#include <string>

#include "Infrastructure.h"

namespace krtu::detail
{
/// What every announcements request says about this device: platform, build, the locale when it is a tag the server
/// takes, and the launch's session when there is one.
class AnnouncementsWire
{
public:
    AnnouncementsWire(const Resolved& opts, std::function<std::optional<std::string>()> session);

    const std::string& platform() const { return opts_.platform; }
    const std::string& build() const { return opts_.build; }
    std::optional<std::string> locale() const;
    std::optional<std::string> session() const { return session_(); }
    /// `body` with the locale and the session added.
    Json stamp(Json body) const;

private:
    const Resolved& opts_;
    std::function<std::optional<std::string>()> session_;
};
}  // namespace krtu::detail
