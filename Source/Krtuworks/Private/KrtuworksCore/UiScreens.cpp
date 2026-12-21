#include "UiScreens.h"

#include <stdexcept>

#include "ExhaustiveSwitch.h"
#include "KrtuworksCore/Qr.h"

namespace krtu::detail
{
namespace
{
/// What every screen of `kind` carries before its builder fills in the rest; a kind added to the enum fails to compile here.
UiScreen baseScreen(UiScreenKind kind)
{
    UiScreen screen;
    screen.kind = kind;
    KRTU_EXHAUSTIVE_SWITCH_BEGIN
    switch (kind)
    {
    case UiScreenKind::Age:
    case UiScreenKind::Terms:
        screen.termsUrl = uiTermsUrl;
        screen.privacyUrl = uiPrivacyUrl;
        break;
    case UiScreenKind::Underage:
    case UiScreenKind::Conflict:
    case UiScreenKind::Error:
    case UiScreenKind::Waiting:
    case UiScreenKind::Device:
    case UiScreenKind::Crash:
        break;
    }
    KRTU_EXHAUSTIVE_SWITCH_END
    return screen;
}
}  // namespace

UiScreen ageScreen(const std::string& locale, std::int64_t nowMs, bool signIn, AgeProblem problem)
{
    UiScreen screen = baseScreen(UiScreenKind::Age);
    screen.order = dateOrder(locale);
    screen.years = birthYears(nowMs);
    screen.signIn = signIn;
    screen.problem = problem;
    return screen;
}

UiScreen termsScreen()
{
    UiScreen screen = baseScreen(UiScreenKind::Terms);
    return screen;
}

UiScreen underageScreen()
{
    UiScreen screen = baseScreen(UiScreenKind::Underage);
    return screen;
}

UiScreen conflictScreen(const std::string& slot, const SaveCard& first, const SaveCard& second)
{
    UiScreen screen = baseScreen(UiScreenKind::Conflict);
    screen.slot = slot;
    screen.cards = {first, second};
    return screen;
}

UiScreen messageScreen(const std::string& message, bool retry, bool signIn, bool startOver)
{
    UiScreen screen = baseScreen(UiScreenKind::Error);
    screen.message = message;
    screen.retry = retry;
    screen.signIn = signIn;
    screen.startOver = startOver;
    return screen;
}

UiScreen waitingScreen(const std::string& url)
{
    UiScreen screen = baseScreen(UiScreenKind::Waiting);
    screen.url = url;
    return screen;
}

UiScreen deviceScreen(const DeviceLink& link, bool expired)
{
    UiScreen screen = baseScreen(UiScreenKind::Device);
    screen.code = link.userCode;
    screen.uri = shortAddress(link.verificationUri);
    screen.uriComplete = link.verificationUriComplete.empty() ? link.verificationUri : link.verificationUriComplete;
    try
    {
        screen.qr = qrModules(screen.uriComplete);
    }
    catch (const std::length_error&)
    {
        // An address too long for the QR code: the code and the short address are on the screen all the same.
    }
    screen.expired = expired;
    return screen;
}

UiScreen crashScreen(const std::string& problem, const std::string& written)
{
    UiScreen screen = baseScreen(UiScreenKind::Crash);
    screen.crashProblem = problem;
    screen.crashText = written;
    return screen;
}
}  // namespace krtu::detail
