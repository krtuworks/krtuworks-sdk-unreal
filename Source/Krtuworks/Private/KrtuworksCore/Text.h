#pragma once

#include <cstddef>
#include <string>

namespace krtu::detail
{
/// `text` as the server takes it: every byte that is not part of a well-formed UTF-8 character (a half of a surrogate pair, an overlong or truncated
/// sequence) becomes U+FFFD, and NUL is left out. The server refuses neither kind for good, and a batch it refuses for good never goes.
std::string wellFormed(const std::string& text);
/// The first `max` UTF-16 units of the well-formed `text` (the server counts as JavaScript does: a character past U+FFFF is two), never cutting a character.
std::string clipText(const std::string& text, std::size_t max);
/// The last `max` UTF-16 units of the well-formed `text`, never starting inside a character.
std::string clipTail(const std::string& text, std::size_t max);
/// The first `max` bytes of the well-formed `text`, never cutting a character (for a limit the platform counts in bytes).
std::string clipBytes(const std::string& text, std::size_t max);
}  // namespace krtu::detail
