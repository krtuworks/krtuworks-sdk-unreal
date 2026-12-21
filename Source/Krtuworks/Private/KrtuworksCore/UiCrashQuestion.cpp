#include "UiCrashQuestion.h"

#include "Infrastructure.h"
#include "Text.h"
#include "UiMemory.h"
#include "UiScreens.h"

namespace krtu::detail
{
namespace
{
const char* const crashAskedKey = "krtu:ui:crashAsked";
/// What the report's description holds at most (characters).
constexpr std::size_t crashTextCharacters = 4000;

/// `text` without the space around it, cut to `crashTextCharacters` characters (never inside a UTF-8 character).
std::string crashAnswerText(const std::string& text)
{
    return clipText(trimSpace(text), crashTextCharacters);
}
}  // namespace

UiCrashOutcome UiCrashQuestion::ask()
{
    Client& client = context_.client();
    const UiOptions& options = context_.options();
    const auto last = client.crashedLastTime();
    const auto player = client.player();
    if (!options.askAfterCrash || !context_.host().asksAfterCrash() || !last || last->late || last->crashLoop || !player) return UiCrashOutcome::Skipped;
    if (last->subject && *last->subject != player->subject) return UiCrashOutcome::Skipped;
    if (!client.moduleStates()["bugReports"] || rememberedText(options.memory->get(crashAskedKey)) == last->at) return UiCrashOutcome::Skipped;
    if (asking_.exchange(true)) return UiCrashOutcome::Skipped;
    struct Reset
    {
        std::atomic<bool>& flag;
        ~Reset() { flag.store(false); }
    } reset{asking_};
    options.memory->set(crashAskedKey, Json(last->at).dump());
    // The question is about this player's crash: whoever plays when the corner or the form is answered,
    // the words are this player's, never shown to or sent for another.
    const std::string owner = player->subject;
    if (context_.host().askCrash() != UiCrashAnswer::Tell) return UiCrashOutcome::Cancelled;
    return askForm(owner, *last);
}

UiCrashOutcome UiCrashQuestion::askForm(const std::string& owner, const CrashedLastTime& last)
{
    std::lock_guard<std::recursive_mutex> lock(context_.flow());
    try
    {
        std::string problem;
        std::string written;
        for (;;)
        {
            if (context_.playerSubject() != owner) return UiCrashOutcome::Cancelled;
            const UiAnswer answer = context_.ask(crashScreen(problem, written));
            if (answer.kind != UiAnswerKind::Send || context_.playerSubject() != owner) return UiCrashOutcome::Cancelled;
            const std::string text = crashAnswerText(answer.text);
            if (text.empty()) continue;
            written = answer.text;
            try
            {
                BugReportInput report;
                report.category = "CRASH";
                report.description = text;
                report.crashSessionId = last.sessionId;
                context_.client().reportBug(report);
                context_.host().notice(context_.t("crash.sent"));
                return UiCrashOutcome::Sent;
            }
            catch (const Error& err)
            {
                if (err.code() == "module_disabled") return UiCrashOutcome::Cancelled;
                problem = context_.t(err.code() == "too_many_reports" ? "crash.waiting" : "error.generic");
            }
            catch (const std::exception&)
            {
                problem = context_.t("error.generic");
            }
        }
    }
    catch (const UiHostClosed&)
    {
        return UiCrashOutcome::Cancelled;
    }
}
}  // namespace krtu::detail
