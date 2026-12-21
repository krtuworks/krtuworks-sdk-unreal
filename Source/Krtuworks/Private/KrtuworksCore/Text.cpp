#include "Text.h"

namespace krtu::detail
{
namespace
{
constexpr const char replacement[] = "\xEF\xBF\xBD";

bool continuation(const std::string& text, std::size_t at)
{
    return at < text.size() && (static_cast<unsigned char>(text[at]) & 0xC0) == 0x80;
}

/// How many bytes of a well-formed character start at `at` (0 when none does).
std::size_t characterAt(const std::string& text, std::size_t at)
{
    const auto b = static_cast<unsigned char>(text[at]);
    if (b < 0x80) return 1;
    if (b >= 0xC2 && b <= 0xDF) return continuation(text, at + 1) ? 2 : 0;
    if (b >= 0xE0 && b <= 0xEF)
    {
        if (!continuation(text, at + 1) || !continuation(text, at + 2)) return 0;
        const auto second = static_cast<unsigned char>(text[at + 1]);
        if (b == 0xE0 && second < 0xA0) return 0;
        if (b == 0xED && second >= 0xA0) return 0;
        return 3;
    }
    if (b >= 0xF0 && b <= 0xF4)
    {
        if (!continuation(text, at + 1) || !continuation(text, at + 2) || !continuation(text, at + 3)) return 0;
        const auto second = static_cast<unsigned char>(text[at + 1]);
        if (b == 0xF0 && second < 0x90) return 0;
        if (b == 0xF4 && second >= 0x90) return 0;
        return 4;
    }
    return 0;
}

/// The bytes of one ill-formed unit starting at `at`: a surrogate's three bytes are one unit (as a lone surrogate is one in JavaScript), any other bad byte is its own.
std::size_t badUnitAt(const std::string& text, std::size_t at)
{
    if (static_cast<unsigned char>(text[at]) == 0xED && continuation(text, at + 1) && static_cast<unsigned char>(text[at + 1]) >= 0xA0 && continuation(text, at + 2)) return 3;
    return 1;
}

std::size_t unitsOf(std::size_t width)
{
    return width == 4 ? 2 : 1;
}
}  // namespace

std::string wellFormed(const std::string& text)
{
    std::string clean;
    clean.reserve(text.size());
    for (std::size_t at = 0; at < text.size();)
    {
        if (text[at] == '\0')
        {
            ++at;
            continue;
        }
        const std::size_t width = characterAt(text, at);
        if (width > 0)
        {
            clean.append(text, at, width);
            at += width;
            continue;
        }
        clean += replacement;
        at += badUnitAt(text, at);
    }
    return clean;
}

std::string clipText(const std::string& text, std::size_t max)
{
    const auto clean = wellFormed(text);
    std::size_t units = 0;
    std::size_t at = 0;
    while (at < clean.size())
    {
        const std::size_t width = characterAt(clean, at);
        if (units + unitsOf(width) > max) break;
        units += unitsOf(width);
        at += width;
    }
    return clean.substr(0, at);
}

std::string clipTail(const std::string& text, std::size_t max)
{
    const auto clean = wellFormed(text);
    std::size_t units = 0;
    std::size_t from = clean.size();
    while (from > 0)
    {
        std::size_t start = from - 1;
        while (start > 0 && continuation(clean, start)) --start;
        const std::size_t width = from - start;
        if (units + unitsOf(width) > max) break;
        units += unitsOf(width);
        from = start;
    }
    return clean.substr(from);
}

std::string clipBytes(const std::string& text, std::size_t max)
{
    const auto clean = wellFormed(text);
    if (clean.size() <= max) return clean;
    std::size_t end = max;
    while (end > 0 && continuation(clean, end)) --end;
    return clean.substr(0, end);
}
}  // namespace krtu::detail
