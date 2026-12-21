#include "KrtuworksCore/UiText.h"

#include "ContractData.h"

namespace krtu
{
namespace
{
const std::string& templateFor(const UiTexts& texts, const std::string& key)
{
    const auto own = texts.find(key);
    if (own != texts.end()) return own->second;
    const auto& defaults = uiDefaultTexts();
    const auto found = defaults.find(key);
    return found != defaults.end() ? found->second : key;
}

bool isMarkLetter(char c)
{
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
}

/// The end of the `{name}` mark that starts at `at` (one past its closing brace), or `at` when none starts there.
std::size_t markEnd(const std::string& text, std::size_t at)
{
    if (text[at] != '{') return at;
    std::size_t i = at + 1;
    while (i < text.size() && isMarkLetter(text[i])) ++i;
    return i > at + 1 && i < text.size() && text[i] == '}' ? i + 1 : at;
}
}  // namespace

const UiTexts& uiDefaultTexts()
{
    static const UiTexts table = [] {
        UiTexts built;
        for (const auto& text : contract::uiTexts) built.emplace(text.key, text.value);
        return built;
    }();
    return table;
}

std::string textFor(const UiTexts& texts, const std::string& key, const std::map<std::string, std::string>& vars)
{
    std::string out;
    for (const auto& part : textSegments(texts, key))
    {
        if (!part.mark)
        {
            out += part.text;
            continue;
        }
        const auto value = vars.find(part.text);
        out += value != vars.end() ? value->second : "{" + part.text + "}";
    }
    return out;
}

std::vector<TextSegment> textSegments(const UiTexts& texts, const std::string& key)
{
    const std::string& text = templateFor(texts, key);
    std::vector<TextSegment> out;
    std::string plain;
    std::size_t at = 0;
    while (at < text.size())
    {
        const std::size_t end = markEnd(text, at);
        if (end == at)
        {
            plain += text[at++];
            continue;
        }
        if (!plain.empty()) out.push_back({plain, false});
        plain.clear();
        out.push_back({text.substr(at + 1, end - at - 2), true});
        at = end;
    }
    if (!plain.empty()) out.push_back({plain, false});
    return out;
}
}  // namespace krtu
