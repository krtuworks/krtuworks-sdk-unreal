#include "CrashesFixed.h"

#include <algorithm>
#include <set>

namespace krtu::detail
{
namespace
{
constexpr std::size_t toldKept = ToldFixes::maxKept;
}  // namespace

std::string CrashesFixed::key(const std::string& who) const
{
    return "krtu:" + opts_.clientId + ":crashesFixed:" + who;
}

CrashesFixed::Told CrashesFixed::newlyFixed(const std::vector<CrashIssueView>& issues, const std::optional<std::vector<std::string>>& told)
{
    std::vector<std::string> fixedIds;
    for (const auto& i : issues)
        if (i.status == "RESOLVED") fixedIds.push_back(i.id);
    Told out;
    if (!told)
    {
        out.told.assign(fixedIds.begin(), fixedIds.begin() + static_cast<std::ptrdiff_t>((std::min)(fixedIds.size(), toldKept)));
        return out;
    }
    const std::set<std::string> seen(told->begin(), told->end());
    for (const auto& i : issues)
        if (i.status == "RESOLVED" && seen.count(i.id) == 0) out.fixed.push_back(i);
    std::set<std::string> added;
    for (const auto& id : fixedIds)
        if (out.told.size() < toldKept && added.insert(id).second) out.told.push_back(id);
    for (const auto& id : *told)
        if (out.told.size() < toldKept && added.insert(id).second) out.told.push_back(id);
    return out;
}

void CrashesFixed::keepRecord(const std::optional<std::string>& player)
{
    if (player) told_.keepRecord(*player);
}

void CrashesFixed::drop(const std::string& owner)
{
    told_.drop(owner);
}

std::vector<CrashIssueView> CrashesFixed::mine()
{
    const auto player = context_.subject();
    const auto answer = api_.player("/v1/me/crashes", PlayerCall());
    std::vector<CrashIssueView> issues;
    for (const auto& item : answer.body()["issues"].items())
        if (item.isObject()) issues.push_back(CrashIssueView::fromJson(item));
    if (player)
    {
        told_.tell<CrashIssueView>(
            *player, [this, &player] { return context_.subject() == player; }, [&issues](const std::optional<std::vector<std::string>>& told) { return newlyFixed(issues, told); },
            [](const CrashIssueView& issue) { return issue.id; }, [this, &player](const CrashIssueView& issue) { return context_.fixedTold && context_.fixedTold(*player, issue); });
    }
    if (context_.subject() != player) throw Error("context_changed", "The player changed while the crashes were read; they were dropped.");
    return issues;
}

void CrashesFixed::checkFixed()
{
    const auto player = context_.subject();
    if (player && told_.hasRecord(*player)) mine();
}
}  // namespace krtu::detail
