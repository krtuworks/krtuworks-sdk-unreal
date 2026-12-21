#include "AnnouncementsChecks.h"

#include <algorithm>

#include "AnnouncementsParse.h"

namespace krtu::detail
{
AnnouncementsChecks::AnnouncementsChecks(Api& api, AnnouncementsCopies& copies, AnnouncementsModule& module, AnnouncementsTickets& tickets, AnnouncementsTiming& timing,
    const AnnouncementsWire& wire)
    : api_(api), copies_(copies), module_(module), tickets_(tickets), timing_(timing), wire_(wire)
{
}

std::vector<AnnouncementCheck> AnnouncementsChecks::check(const std::string& owner, const std::vector<std::pair<std::string, std::string>>& items,
    std::optional<std::int64_t> timeoutMs)
{
    std::vector<std::tuple<std::string, std::string, std::string>> asked;
    for (const auto& item : items)
    {
        if (const auto ticket = tickets_.ticketOf(owner, item.first)) asked.emplace_back(item.first, *ticket, item.second);
    }
    return checkTickets(owner, asked, timeoutMs, [](const std::vector<AnnouncementCheck>&) {});
}

std::size_t AnnouncementsChecks::pieceSize(std::size_t rest)
{
    std::lock_guard<std::mutex> lock(mutex_);
    return (std::min)(maxItems_, rest);
}

std::vector<AnnouncementCheck> AnnouncementsChecks::results(const Json& json)
{
    std::vector<AnnouncementCheck> out;
    if (!json["items"].isArray()) return out;
    for (const auto& r : json["items"].items())
    {
        AnnouncementCheck result;
        result.id = ann::text(r, "id");
        result.surface = ann::text(r, "surface") == "inbox" ? "inbox" : "popup";
        result.state = ann::text(r, "state");
        if (result.state == "visible") result.item = ann::itemOf(r["item"]);
        out.push_back(std::move(result));
    }
    return out;
}

std::vector<AnnouncementCheck> AnnouncementsChecks::checkTickets(const std::string& owner, const std::vector<std::tuple<std::string, std::string, std::string>>& items,
    std::optional<std::int64_t> budgetMs, const std::function<void(const std::vector<AnnouncementCheck>&)>& take)
{
    const bool bounded = budgetMs.has_value();
    const std::int64_t deadline = bounded ? timing_.monotonicMs() + budgetMs.value_or(0) : 0;
    std::vector<AnnouncementCheck> out;
    std::vector<std::tuple<std::string, std::string, std::string>> rest = items;
    const auto ticket = module_.ticketNow();
    while (!rest.empty())
    {
        if (module_.isOff()) break;
        if (bounded && timing_.monotonicMs() >= deadline) break;
        const std::size_t size = pieceSize(rest.size());
        Json list = Json::array();
        for (std::size_t i = 0; i < size; ++i)
        {
            list.push(Json::object({{"id", std::get<0>(rest[i])}, {"ticket", std::get<1>(rest[i])}, {"surface", std::get<2>(rest[i])}}));
        }
        const Json body = wire_.stamp(Json::object({{"platform", wire_.platform()}, {"items", list}}));
        Json json;
        try
        {
            PlayerCall call;
            call.method = "POST";
            call.owner = owner;
            call.json = body;
            json = api_.player("/v1/me/announcements/check", call).body();
        }
        catch (const Error& err)
        {
            const auto limit = err.details().getInt("maxItems");
            if (err.code() == "too_many_items" && limit && *limit >= 1)
            {
                // The limit fell: the rest goes in smaller pieces, in this same round.
                std::lock_guard<std::mutex> lock(mutex_);
                maxItems_ = static_cast<std::size_t>(*limit);
                continue;
            }
            if (err.code() == AnnouncementsModule::offCode) module_.readSaidOff(ticket);
            break;
        }
        // A synchronous call cannot be cut short: an answer past the budget is not taken, its items stay unconfirmed.
        if (bounded && timing_.monotonicMs() > deadline) break;
        if (!module_.applies(ticket, true)) break;
        copies_.takeSettings(json);
        const auto got = results(json);
        std::vector<AnnouncementItem> fresh;
        for (const auto& r : got)
        {
            if (r.item) fresh.push_back(*r.item);
        }
        tickets_.remember(owner, fresh);
        out.insert(out.end(), got.begin(), got.end());
        take(got);
        rest.erase(rest.begin(), rest.begin() + static_cast<std::ptrdiff_t>(size));
    }
    return out;
}
}  // namespace krtu::detail
