#pragma once

#include "CrashesModel.h"

namespace krtu::detail::crashbody
{
/// The body the server takes for a crash: the crash itself always, what the player did and where only with `statsOn`, all of it
/// cut to the sizes the server takes.
Json make(const CrashBodyInput& input, const Resolved& opts);
}  // namespace krtu::detail::crashbody
