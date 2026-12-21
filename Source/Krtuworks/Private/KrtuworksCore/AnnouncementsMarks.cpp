#include "AnnouncementsMarks.h"

namespace krtu::detail
{
AnnouncementsMarks::AnnouncementsMarks(std::function<std::optional<std::string>()> subject, AnnouncementsTiming& timing, AnnouncementsCopies& copies,
    AnnouncementsWindow& window, AnnouncementsInboxReads& inbox, AnnouncementsQueue& queue)
    : subject_(std::move(subject)), timing_(timing), copies_(copies), window_(window), inbox_(inbox), queue_(queue)
{
}

std::optional<AnnouncementView> AnnouncementsMarks::viewOf(const std::string& owner, const std::string& id, const std::string& surface)
{
    return surface == "popup" ? window_.viewOf(owner, id) : inbox_.viewOf(owner, id);
}

void AnnouncementsMarks::offered(const std::vector<std::string>& ids)
{
    const auto owner = subject_();
    if (!owner) return;
    const auto now = timing_.nowSeconds();
    window_.begin(*owner, ids);
    copies_.edit(*owner, [&](Json& copy) {
        for (const auto& id : ids) copy["offered"][id] = now;
    });
    for (const auto& id : ids) queue_.add(*owner, id, "offered", "popup", uuidV4(), now, std::nullopt);
}

void AnnouncementsMarks::seen(const std::string& id, const std::string& surface)
{
    const auto owner = subject_();
    if (!owner) return;
    const auto now = timing_.nowSeconds();
    const AnnouncementView view{uuidV4(), now};
    if (surface == "popup")
    {
        if (!window_.trySee(*owner, id, view)) return;
    }
    else
    {
        inbox_.recordView(*owner, id, view);
        inbox_.readHere(*owner, {id});
    }
    queue_.add(*owner, id, "seen", surface, view.impressionId, now, std::nullopt);
}

void AnnouncementsMarks::clicked(const std::string& id, const std::string& surface)
{
    const auto owner = subject_();
    if (!owner) return;
    const auto now = timing_.nowSeconds();
    const auto view = viewOf(*owner, id, surface).value_or(AnnouncementView{uuidV4(), now});
    inbox_.readHere(*owner, {id});
    queue_.add(*owner, id, "click", surface, view.impressionId, now, view.seenAt);
}

void AnnouncementsMarks::closed(const std::vector<std::string>& ids, const std::string& surface)
{
    const auto owner = subject_();
    if (!owner) return;
    const auto now = timing_.nowSeconds();
    std::vector<std::pair<std::string, AnnouncementView>> closing;
    for (const auto& id : ids)
    {
        if (const auto view = viewOf(*owner, id, surface)) closing.emplace_back(id, *view);
    }
    if (surface == "popup") window_.end();
    if (closing.empty()) return;
    std::vector<std::string> closedIds;
    for (const auto& c : closing) closedIds.push_back(c.first);
    inbox_.readHere(*owner, closedIds);
    for (const auto& c : closing) queue_.add(*owner, c.first, "close", surface, c.second.impressionId, now, c.second.seenAt);
}
}  // namespace krtu::detail
