#include "UiPlayers.h"

#include "UiOutcomes.h"
#include "UiScreens.h"

namespace krtu::detail
{
UiResult UiPlayers::ensurePlayer()
{
    std::lock_guard<std::recursive_mutex> lock(context_.flow());
    Client& client = context_.client();
    try
    {
        if (const auto player = client.player()) return signedIn(*player);
        // A game that needs the server on its very first launch waits for it.
        while (client.getGate().firstLaunchOffline)
        {
            if (context_.ask(messageScreen(context_.t("error.firstLaunch"), true)).kind != UiAnswerKind::Retry) return offline(UiOfflineReason::Unavailable);
            try
            {
                client.refreshConfig();
            }
            catch (const std::exception&)
            {
                // Still no server: the screen asks again.
            }
        }
        if (const auto blocked = gateProblem()) return failOffline(context_, *blocked);
        if (age_.underageNow()) return offline(UiOfflineReason::Underage);
        if (!context_.options().guests)
        {
            const UiResult result = signIn_.signIn(CancelToken());
            return result.status == UiStatus::Cancelled ? offline(UiOfflineReason::Unavailable) : result;
        }
        return guestFlow();
    }
    catch (const UiHostClosed&)
    {
        return offline(UiOfflineReason::Unavailable);
    }
}

UiResult UiPlayers::guestFlow()
{
    const UiOptions& options = context_.options();
    std::optional<std::string> birthDate;
    std::optional<std::string> terms;
    for (;;)
    {
        std::optional<Error> failure;
        try
        {
            return signedIn(context_.client().signInAsGuest(birthDate, terms));
        }
        catch (const Error& err)
        {
            failure = err;
        }
        catch (const std::exception&)
        {
            // Not the SDK's own failure: the generic error screen below.
        }
        if (failure)
        {
            const std::string& code = failure->code();
            if (code == "birth_date_required" || code == "invalid_birth_date")
            {
                const UiAge::Outcome outcome = age_.ask(code == "invalid_birth_date" ? AgeProblem::Invalid : AgeProblem::None);
                if (outcome.result) return *outcome.result;
                birthDate = outcome.birthDate;
                terms = std::string(Client::currentTerms);
                continue;
            }
            if (code == "too_young")
            {
                if (birthDate) age_.rememberUnderage(*birthDate);
                context_.ask(underageScreen());
                return offline(UiOfflineReason::Underage);
            }
            const auto asked = failure->details().getString("terms");
            if (code == "terms_required" && asked && asked != terms)
            {
                // Only an explicit accept sends the new terms; any other answer (also a dialog the game closed) leaves the game offline with nothing granted.
                if (context_.ask(termsScreen()).kind != UiAnswerKind::Accept) return offline(UiOfflineReason::Unavailable);
                terms = asked;
                continue;
            }
        }
        const ErrorScreen shown = failure ? errorScreen(*failure, options.texts, options.locale, context_.offsetAt(context_.nowMs())) : errorScreen(options.texts);
        // A guest key the server would not open: besides trying again, the player can sign in with a Krtuworks ID or start over as a new guest.
        const bool refused = failure && failure->code() == "device_key_refused";
        const UiAnswer answer = context_.ask(messageScreen(shown.message, shown.retry, refused && signIn_.offered(), refused));
        if (refused && answer.kind == UiAnswerKind::SignIn)
        {
            const UiResult signedIn = signIn_.signIn(CancelToken());
            if (signedIn.status != UiStatus::Cancelled) return signedIn;
            continue;
        }
        if (refused && answer.kind == UiAnswerKind::StartOver)
        {
            // The key the screen was shown for: a screen that stood open while another client moved on changes nothing.
            try
            {
                context_.client().startNewGuest(failure->details().getString("keyThumbprint"), failure->details().getInt("keyAttempt"));
            }
            catch (const Error& startErr)
            {
                // A store that refuses to drop the key ends in a screen, never in a throw.
                return failOffline(context_, errorScreen(startErr, options.texts, options.locale, context_.offsetAt(context_.nowMs())));
            }
            catch (const std::exception&)
            {
                return failOffline(context_, errorScreen(options.texts));
            }
            birthDate.reset();
            terms.reset();
            continue;
        }
        if (answer.kind != UiAnswerKind::Retry) return offline(UiOfflineReason::Unavailable);
    }
}

std::optional<ErrorScreen> UiPlayers::gateProblem() const
{
    const Gate gate = context_.client().getGate();
    if (gate.maintenance)
    {
        const bool own = gate.maintenanceMessage && !gate.maintenanceMessage->empty();
        return ErrorScreen{own ? *gate.maintenanceMessage : context_.t("error.maintenance"), false};
    }
    if (gate.updateRequired) return ErrorScreen{context_.t("error.update"), false};
    return std::nullopt;
}
}  // namespace krtu::detail
