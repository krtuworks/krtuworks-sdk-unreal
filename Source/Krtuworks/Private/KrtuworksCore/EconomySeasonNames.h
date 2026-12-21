#pragma once

#include "KrtuworksCore/Json.h"

namespace krtu::detail::eco
{
/// The names an inventory answer gives its seasons, with the season each name belongs to: `{track: {key, name}}`. The kept copy holds them per
/// language: its money comes from the newest answer, its names from the newest answer of the language asked.
Json seasonNamesOf(const Json& raw);
/// A copy of the answer with its seasons named by `names`: a season whose key differs from the one the names were read for (the season changed
/// meanwhile) has no name in this language and gets none, never another language's.
Json withSeasonNames(const Json& raw, const Json& names);
}  // namespace krtu::detail::eco
