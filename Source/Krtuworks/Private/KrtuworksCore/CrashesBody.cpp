#include "CrashesBody.h"

#include <cmath>

#include "Text.h"

namespace krtu::detail::crashbody
{
namespace
{
constexpr std::size_t crashMaxFrames = 100;
constexpr std::size_t crashFramesBytes = 80000;
constexpr std::size_t crashMaxMessage = 2000;
constexpr std::size_t crashBreadcrumbs = 100;
constexpr std::size_t crashBreadcrumbsBytes = 60000;
constexpr std::size_t crashLogBytes = 60000;
/// The body's log as written into JSON (control characters take six bytes each) stays under this, so the whole body stays under the server's 256 KiB.
constexpr std::size_t crashLogBodyBytes = 100000;

std::optional<std::string> crashText(const std::optional<std::string>& value, std::size_t units)
{
    if (!value) return std::nullopt;
    const auto trimmed = trimSpace(*value);
    if (trimmed.empty()) return std::nullopt;
    return clipText(trimmed, units);
}

bool crashHexOffset(const std::string& text)
{
    if (text.size() < 3 || text.size() > 18 || text[0] != '0' || (text[1] != 'x' && text[1] != 'X')) return false;
    for (std::size_t i = 2; i < text.size(); ++i)
    {
        const char c = text[i];
        if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F'))) return false;
    }
    return true;
}

Json crashFrameJson(const CrashFrame& f)
{
    auto json = Json::object();
    if (const auto v = crashText(f.function, 500)) json["function"] = *v;
    if (const auto v = crashText(f.module, 300)) json["module"] = *v;
    if (const auto v = crashText(f.file, 500)) json["file"] = *v;
    if (f.line && *f.line >= 0 && *f.line <= 10000000) json["line"] = *f.line;
    if (f.column && *f.column >= 0 && *f.column <= 10000000) json["column"] = *f.column;
    if (f.inApp) json["inApp"] = *f.inApp;
    if (f.moduleOffset && crashHexOffset(*f.moduleOffset)) json["moduleOffset"] = *f.moduleOffset;
    return json;
}

/// The size of a JSON array of items of these sizes.
std::size_t crashArrayBytes(const std::vector<std::size_t>& sizes, std::size_t from, std::size_t to)
{
    if (from >= to) return 2;
    std::size_t total = 2 + (to - from - 1);
    for (std::size_t i = from; i < to; ++i) total += sizes[i];
    return total;
}

/// The newest items that fit `bytes`: drops from the front.
std::vector<Json> crashFitNewest(const std::vector<Json>& items, std::size_t bytes)
{
    std::vector<std::size_t> sizes;
    for (const auto& item : items) sizes.push_back(item.dump().size());
    std::size_t from = 0;
    while (from < items.size() && crashArrayBytes(sizes, from, items.size()) > bytes) ++from;
    return std::vector<Json>(items.begin() + static_cast<std::ptrdiff_t>(from), items.end());
}

/// The top frames that fit: drops from the bottom.
std::vector<Json> crashFitTop(const std::vector<CrashFrame>& frames)
{
    std::vector<Json> items;
    for (std::size_t i = 0; i < frames.size() && i < crashMaxFrames; ++i) items.push_back(crashFrameJson(frames[i]));
    std::vector<std::size_t> sizes;
    for (const auto& item : items) sizes.push_back(item.dump().size());
    std::size_t to = items.size();
    while (to > 0 && crashArrayBytes(sizes, 0, to) > crashFramesBytes) --to;
    items.resize(to);
    return items;
}

/// The newest lines that fit; a log is cut at line starts.
std::string crashFitLog(std::string log)
{
    while (!log.empty() && (log.size() > crashLogBytes || Json(log).dump().size() > crashLogBodyBytes))
    {
        const auto cut = log.find('\n');
        log = cut == std::string::npos ? std::string() : log.substr(cut + 1);
    }
    return log;
}
}  // namespace

Json make(const CrashBodyInput& in, const Resolved& opts)
{
    const auto frames = crashFitTop(in.frames);
    std::vector<Json> crumbs;
    if (in.statsOn)
    {
        const auto start = in.breadcrumbs.size() > crashBreadcrumbs ? in.breadcrumbs.size() - crashBreadcrumbs : 0;
        crumbs = crashFitNewest(std::vector<Json>(in.breadcrumbs.begin() + static_cast<std::ptrdiff_t>(start), in.breadcrumbs.end()), crashBreadcrumbsBytes);
    }
    const auto log = in.statsOn ? crashFitLog(in.log) : std::string();
    std::optional<std::string> level;
    if (in.statsOn && in.level)
    {
        const auto trimmed = trimSpace(*in.level);
        if (!trimmed.empty()) level = clipText(trimmed, 200);
    }
    const auto exceptionType = in.exceptionType.empty() ? std::string() : clipText(in.exceptionType, 200);
    const auto message = in.message.empty() ? std::string() : clipText(in.message, crashMaxMessage);

    auto body = Json::object({{"reportId", in.reportId}, {"kind", in.kind}, {"handled", in.handled}, {"fatal", in.fatal}});
    if (!exceptionType.empty()) body["exceptionType"] = exceptionType;
    // An exception that names nothing at all is still a crash: the server needs one of them.
    if (!message.empty()) body["message"] = message;
    else if (exceptionType.empty() && frames.empty() && in.kind == "EXCEPTION") body["message"] = "Unknown error";
    if (!frames.empty())
    {
        auto list = Json::array();
        for (const auto& f : frames) list.push(f);
        body["frames"] = std::move(list);
    }
    body["platform"] = opts.platform;
    body["build"] = in.build;
    if (in.sessionId) body["sessionId"] = *in.sessionId;
    body["occurredAt"] = in.occurredAt;
    if (opts.device)
    {
        auto device = opts.device->toJson();
        if (!device.empty()) body["device"] = std::move(device);
    }
    if (in.memory)
    {
        auto memory = Json::object();
        if (in.memory->usedMb) memory["usedMb"] = *in.memory->usedMb;
        if (in.memory->availableMb) memory["availableMb"] = *in.memory->availableMb;
        memory["lowMemory"] = in.memory->lowMemory;
        if (in.memory->usedMb || in.memory->availableMb || in.memory->lowMemory) body["memory"] = std::move(memory);
    }
    if (opts.locale && !opts.locale->empty()) body["locale"] = *opts.locale;
    if (level) body["level"] = *level;
    const auto& p = in.position;
    if (in.statsOn && p && !p->area.empty() && utf16Length(p->area) <= 100 && std::isfinite(p->x) && std::isfinite(p->y) && std::fabs(p->x) <= 1e9 && std::fabs(p->y) <= 1e9)
    {
        auto position = Json::object({{"area", p->area}, {"x", p->x}, {"y", p->y}});
        if (p->z && std::isfinite(*p->z) && std::fabs(*p->z) <= 1e9) position["z"] = *p->z;
        body["position"] = std::move(position);
    }
    if (!crumbs.empty())
    {
        auto list = Json::array();
        for (const auto& c : crumbs) list.push(c);
        body["breadcrumbs"] = std::move(list);
    }
    if (!log.empty()) body["log"] = log;
    return body;
}
}  // namespace krtu::detail::crashbody
