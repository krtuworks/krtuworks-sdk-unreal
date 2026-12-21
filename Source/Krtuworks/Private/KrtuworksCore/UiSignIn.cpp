#include "UiSignIn.h"

#include "UiOutcomes.h"

namespace krtu::detail
{
bool UiSignIn::offered() const
{
    return context_.options().signInMode != UiSignInMode::None;
}

UiResult UiSignIn::signIn(const CancelToken& cancel)
{
    std::lock_guard<std::recursive_mutex> lock(context_.flow());
    if (!offered()) return offline(UiOfflineReason::Unavailable);
    const UiOptions& options = context_.options();
    std::optional<Error> failure;
    try
    {
        switch (options.signInMode)
        {
        case UiSignInMode::Browser:
            return signedIn(browser_.run(cancel));
        case UiSignInMode::App:
            return signedIn(context_.client().signInWithApp(options.authenticate, cancel));
        default:
            return signedIn(device_.run(cancel));
        }
    }
    catch (const Cancelled&)
    {
        return cancelled();
    }
    catch (const Error& err)
    {
        failure = err;
    }
    catch (const std::exception&)
    {
        // Not the SDK's own failure: the generic error screen below.
    }
    return failOffline(context_, failure ? errorScreen(*failure, options.texts, options.locale, context_.offsetAt(context_.nowMs())) : errorScreen(options.texts));
}
}  // namespace krtu::detail
