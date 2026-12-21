#pragma once

#include <optional>
#include <string>

#include "Files.h"
#include "Infrastructure.h"
#include "PlatformMirror.h"

namespace krtu::detail
{
/// The player's saves as the app writes them: the file queue takes the save, and the platform's cloud is lined up with it
/// afterwards (on the worker, not in the caller's way). No state and no lock of its own.
class FileSaves
{
public:
    /// `worker` runs what follows a save (the client's settler).
    FileSaves(Files& files, PlatformMirror& mirror, Worker& worker);

    FileVersion save(const std::string& slot, const std::string& data, const std::optional<std::string>& baseVersion);
    FileVersion saveSettings(const std::string& slot, const std::string& data, const std::optional<SaveDevice>& device);
    FileVersion resolve(const std::string& slot, const std::string& keep, const std::string& current);

private:
    Files& files_;
    PlatformMirror& mirror_;
    Worker& worker_;
};
}  // namespace krtu::detail
