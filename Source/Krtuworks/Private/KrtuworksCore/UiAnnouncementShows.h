#pragma once

#include <optional>

#include "KrtuworksCore/Ui.h"
#include "UiContext.h"

namespace krtu::detail
{
/// The launch window and the "Announcements" section, drawn by the host.
class UiAnnouncementShows
{
public:
    explicit UiAnnouncementShows(UiContext& context) : context_(context) {}

    std::optional<AnnouncementAction> window();
    std::optional<AnnouncementAction> inbox();

private:
    UiContext& context_;
};
}  // namespace krtu::detail
