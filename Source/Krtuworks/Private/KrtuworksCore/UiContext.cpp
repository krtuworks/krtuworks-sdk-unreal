#include "UiContext.h"

#include "Infrastructure.h"

namespace krtu::detail
{
std::string UiContext::t(const std::string& key, const std::map<std::string, std::string>& vars) const
{
    return textFor(options_.texts, key, vars);
}

std::string UiContext::platformName(const std::string& platform) const
{
    const std::string key = "platform." + platform;
    return uiDefaultTexts().count(key) > 0 || options_.texts.count(key) > 0 ? t(key) : platform;
}

std::int64_t UiContext::nowMs() const
{
    return options_.now();
}

int UiContext::offsetAt(std::int64_t unixMs) const
{
    return options_.utcOffsetMinutes(unixMs);
}

std::optional<std::string> UiContext::playerSubject() const
{
    const auto player = client_.player();
    if (!player) return std::nullopt;
    return player->subject;
}

void UiContext::assertSamePlayer(const std::optional<std::string>& owner) const
{
    if (playerSubject() != owner) throw Error("context_changed", "The player changed while the save screen was open; nothing was saved.");
}

UiAnswer UiContext::ask(const UiScreen& screen) const
{
    const UiAnswer answer = host_.show(screen, CancelToken());
    host_.close();
    if (answer.kind == UiAnswerKind::Closed) throw UiHostClosed{};
    return answer;
}
}  // namespace krtu::detail
