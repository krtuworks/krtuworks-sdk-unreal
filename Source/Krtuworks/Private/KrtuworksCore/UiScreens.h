#pragma once

#include <cstdint>
#include <optional>
#include <string>

#include "KrtuworksCore/Client.h"
#include "KrtuworksCore/Ui.h"

namespace krtu::detail
{
/// One builder per screen kind: the only place that fills a UiScreen.

UiScreen ageScreen(const std::string& locale, std::int64_t nowMs, bool signIn, AgeProblem problem);
UiScreen termsScreen();
UiScreen underageScreen();
/// The two saves to choose from, `slot` the name the screen shows, the one this device holds (or the server's) first.
UiScreen conflictScreen(const std::string& slot, const SaveCard& first, const SaveCard& second);
UiScreen messageScreen(const std::string& message, bool retry, bool signIn = false, bool startOver = false);
UiScreen waitingScreen(const std::string& url);
/// A console's or TV's sign-in for `link`; `expired` leaves only New code and Cancel.
UiScreen deviceScreen(const DeviceLink& link, bool expired);
/// The "What happened?" form: `problem` is why it is shown again (empty the first time), `written` what the player had written.
UiScreen crashScreen(const std::string& problem, const std::string& written);
}  // namespace krtu::detail
