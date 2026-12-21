#include "MobileAdsLedger.h"

#include <algorithm>
#include <iterator>

namespace krtu::detail
{
namespace
{
constexpr int bannerReportMax = 1000;
/// How long counted impressions wait for their account to send them. The server judges the 7 days (it counts from the session's end, which this device may not know), so the device keeps a little longer and lets the server refuse.
constexpr std::int64_t bannerKeepMs = 14LL * 24 * 60 * 60 * 1000;
/// The most entries (an account's session and placement) the ledger stores; past it the oldest go.
constexpr std::size_t bannerLedgerMax = 500;

/// What a banner counted for one account's session, until the server has it.
struct BannerDebt
{
    std::string owner;
    std::string session;
    std::string placement;
    /// Counted and not yet put in a report.
    int count = 0;
    /// The report whose answer may have been lost: sent again with the same id and the same count until it is answered.
    std::optional<std::string> reportId;
    int reportCount = 0;
    /// When the last impression was counted (wall clock, ms); 0 on an entry that was saved without it.
    std::int64_t at = 0;
};

std::vector<BannerDebt> debtsOf(const std::optional<std::string>& raw)
{
    std::vector<BannerDebt> out;
    if (!raw) return out;
    const auto parsed = Json::parse(*raw);
    if (!parsed || !parsed->isArray()) return out;
    for (const auto& item : parsed->items())
    {
        if (!item.isObject()) continue;
        BannerDebt debt;
        debt.owner = item.getString("owner").value_or("");
        debt.session = item.getString("session").value_or("");
        debt.placement = item.getString("placement").value_or("");
        debt.count = static_cast<int>(item.getInt("count").value_or(0));
        debt.reportId = item.getString("reportId");
        debt.reportCount = static_cast<int>(item.getInt("reportCount").value_or(0));
        debt.at = item.getInt("at").value_or(0);
        out.push_back(std::move(debt));
    }
    return out;
}

Json debtsJson(const std::vector<BannerDebt>& debts)
{
    Json out = Json::array();
    for (const auto& d : debts)
    {
        out.push(Json::object({{"owner", d.owner}, {"session", d.session}, {"placement", d.placement}, {"count", d.count},
            {"reportId", d.reportId ? Json(*d.reportId) : Json()}, {"reportCount", d.reportCount}, {"at", d.at}}));
    }
    return out;
}

/// The ledger's text without the entries of the owners `gone` says yes to.
std::optional<std::string> withoutOwners(const std::string& raw, const std::function<bool(const std::string&)>& gone)
{
    const auto parsed = Json::parse(raw);
    if (!parsed || !parsed->isArray()) return raw;
    auto debts = debtsOf(raw);
    const auto before = debts.size();
    debts.erase(std::remove_if(debts.begin(), debts.end(), [&gone](const BannerDebt& d) { return gone(d.owner); }), debts.end());
    if (debts.size() == before) return raw;
    if (debts.empty()) return std::nullopt;
    return debtsJson(debts).dump();
}
}  // namespace

ownerkeys::SharedRecord bannerLedgerRecord()
{
    return ownerkeys::SharedRecord{"ads:banner", withoutOwners};
}

AdsLedger::AdsLedger(const AdsPlumbing& plumbing) : AdsPlumbing(plumbing)
{
}

std::string AdsLedger::bannerLedgerKey() const
{
    return bannerLedgerRecord().keyOf(opts_.clientId);
}

SharedLock AdsLedger::hold()
{
    return NamedLocks::take(bannerLedgerRecord().lockOf(opts_.clientId), store_);
}

void AdsLedger::add(const AdsBannerScope& scope, const std::string& placement, int count)
{
    const auto now = opts_.wallClockMs();
    const auto lock = hold();
    auto debts = debtsOf(store_.get(bannerLedgerKey()));
    auto debt = std::find_if(debts.begin(), debts.end(), [&](const BannerDebt& d) { return d.owner == scope.owner && d.session == scope.session && d.placement == placement; });
    if (debt == debts.end())
    {
        while (debts.size() >= bannerLedgerMax)
        {
            debts.erase(std::min_element(debts.begin(), debts.end(), [](const BannerDebt& left, const BannerDebt& right) { return left.at < right.at; }));
        }
        BannerDebt fresh;
        fresh.owner = scope.owner;
        fresh.session = scope.session;
        fresh.placement = placement;
        debts.push_back(std::move(fresh));
        debt = std::prev(debts.end());
    }
    debt->count += count;
    debt->at = now;
    store_.set(bannerLedgerKey(), debtsJson(debts).dump());
}

void AdsLedger::report()
{
    const auto current = identity_.player();
    if (!current) return;
    const std::string owner = current->subject;
    const auto now = opts_.wallClockMs();
    const auto lock = hold();
    auto debts = debtsOf(store_.get(bannerLedgerKey()));
    const auto save = [&] {
        if (debts.empty()) store_.remove(bannerLedgerKey());
        else store_.set(bannerLedgerKey(), debtsJson(debts).dump());
    };
    // Entries older than the keep go, whoever they belong to; an entry saved without a time starts its keep now.
    bool pruned = false;
    for (std::size_t at = 0; at < debts.size();)
    {
        if (debts[at].at == 0)
        {
            debts[at].at = now;
            pruned = true;
        }
        else if (now - debts[at].at > bannerKeepMs)
        {
            debts.erase(debts.begin() + static_cast<std::ptrdiff_t>(at));
            pruned = true;
            continue;
        }
        ++at;
    }
    if (pruned) save();
    for (std::size_t at = 0; at < debts.size();)
    {
        auto& debt = debts[at];
        if (debt.owner != owner)
        {
            ++at;
            continue;
        }
        while (debt.reportCount > 0 || debt.count > 0)
        {
            if (debt.reportCount == 0)
            {
                debt.reportCount = std::min(debt.count, bannerReportMax);
                debt.count -= debt.reportCount;
                debt.reportId = uuidV7();
                save();
            }
            try
            {
                PlayerCall request;
                request.method = "POST";
                request.owner = owner;
                request.json = Json::object({{"placement", debt.placement}, {"sessionId", debt.session}, {"count", debt.reportCount}, {"reportId", *debt.reportId}});
                api_.player("/v1/me/ads/banner/impressions", request);
            }
            catch (const Error& err)
            {
                if (err.code() == "context_changed" || err.status() == 0 || err.status() == 408 || err.status() == 429 || err.status() >= 500)
                {
                    save();
                    return;
                }
                // Refused: the same count would be refused again.
            }
            debt.reportCount = 0;
            debt.reportId.reset();
        }
        debts.erase(debts.begin() + static_cast<std::ptrdiff_t>(at));
        save();
    }
}
}  // namespace krtu::detail
