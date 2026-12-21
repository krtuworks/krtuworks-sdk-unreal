#include "FileSaves.h"

namespace krtu::detail
{
FileSaves::FileSaves(Files& files, PlatformMirror& mirror, Worker& worker) : files_(files), mirror_(mirror), worker_(worker)
{
}

FileVersion FileSaves::save(const std::string& slot, const std::string& data, const std::optional<std::string>& baseVersion)
{
    auto saved = files_.save(slot, data, true, baseVersion, std::nullopt);
    worker_.post([this, slot] { mirror_.mirrorFiles(slot); });
    return saved;
}

FileVersion FileSaves::saveSettings(const std::string& slot, const std::string& data, const std::optional<SaveDevice>& device)
{
    auto saved = files_.saveSettings(slot, data, device);
    if (!device && !saved.queued) worker_.post([this, slot] { mirror_.mirrorFiles(slot); });
    return saved;
}

FileVersion FileSaves::resolve(const std::string& slot, const std::string& keep, const std::string& current)
{
    auto kept = files_.resolve(slot, keep, current);
    mirror_.mirrorAfterChoice(slot);
    return kept;
}
}  // namespace krtu::detail
