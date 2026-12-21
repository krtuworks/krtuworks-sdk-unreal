#include "ProgressFold.h"

#include <algorithm>
#include <cmath>

namespace krtu::detail::progressfold
{
std::vector<Contribution> stats(const std::vector<Contribution>& pending, const std::optional<std::string>& kind)
{
    std::vector<Contribution> output;
    for (const auto& c : pending)
    {
        if (output.empty())
        {
            output.push_back(c);
            continue;
        }
        auto& last = output.back();
        if (kind == "SUM" || (!kind && c.op == "add" && last.op == "add"))
        {
            const double sum = last.value + c.value;
            if (std::fabs(sum) < maxValue)
            {
                last.value = sum;
                last.op = "add";
                continue;
            }
        }
        else if (kind == "MAX")
        {
            last.value = (std::max)(last.value, c.value);
            continue;
        }
        else if (kind == "MIN")
        {
            last.value = (std::min)(last.value, c.value);
            continue;
        }
        else if (kind == "LATEST")
        {
            last.value = c.value;
            last.op = c.op;
            continue;
        }
        output.push_back(c);
    }
    return output;
}

std::vector<ScoreContribution> scores(const std::vector<ScoreContribution>& pending, const std::optional<BoardRule>& rule)
{
    if (!rule) return pending;
    std::vector<ScoreContribution> output;
    for (const auto& c : pending)
    {
        if (output.empty() || c.fromPlatform || output.back().fromPlatform)
        {
            output.push_back(c);
            continue;
        }
        auto& last = output.back();
        if (rule->uploadMethod == "FORCE_UPDATE")
            last = c;
        else if (rule->sortOrder == "DESC" ? c.value > last.value : c.value < last.value)
            last = c;
    }
    return output;
}
}  // namespace krtu::detail::progressfold
