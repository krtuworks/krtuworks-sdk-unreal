#include "UiAge.h"

#include "UiMemory.h"
#include "UiOutcomes.h"
#include "UiScreens.h"

namespace krtu::detail
{
namespace
{
const char* const underageKey = "krtu:ui:underageUntil";
}  // namespace

UiAge::Outcome UiAge::ask(AgeProblem first)
{
    AgeProblem problem = first;
    for (;;)
    {
        const std::int64_t now = context_.nowMs();
        const UiAnswer answer = context_.ask(ageScreen(context_.options().locale, now, signIn_.offered(), problem));
        if (answer.kind == UiAnswerKind::SignIn)
        {
            const UiResult result = signIn_.signIn(CancelToken());
            if (result.status != UiStatus::Cancelled) return {"", result};
            // The player came back without signing in.
            problem = AgeProblem::None;
            continue;
        }
        if (answer.kind != UiAnswerKind::Birth) continue;
        const BirthCheck verdict = checkBirth(answer.year, answer.month, answer.day, now);
        if (verdict == BirthCheck::Invalid)
        {
            problem = AgeProblem::Invalid;
            continue;
        }
        const std::string birthDate = isoDate(answer.year, answer.month, answer.day);
        if (verdict == BirthCheck::Underage)
        {
            rememberUnderage(birthDate);
            context_.ask(underageScreen());
            return {"", offline(UiOfflineReason::Underage)};
        }
        if (!answer.accepted)
        {
            problem = AgeProblem::Accept;
            continue;
        }
        return {birthDate, std::nullopt};
    }
}

void UiAge::rememberUnderage(const std::string& birthDate)
{
    const std::string until = turnsThirteen(birthDate);
    const std::string today = utcDay(context_.nowMs());
    context_.options().memory->set(underageKey, Json(until > today ? until : utcDay(context_.nowMs(), 1)).dump());
}

bool UiAge::underageNow() const
{
    const std::string until = rememberedText(context_.options().memory->get(underageKey));
    return !until.empty() && utcDay(context_.nowMs()) < until;
}
}  // namespace krtu::detail
