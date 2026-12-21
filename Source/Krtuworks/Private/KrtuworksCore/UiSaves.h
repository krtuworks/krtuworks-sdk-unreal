#pragma once

#include <optional>
#include <string>
#include <vector>

#include "KrtuworksCore/Ui.h"
#include "UiContext.h"

namespace krtu::detail
{
/// The save screens: two saves of one slot side by side and what the SDK does with the player's pick.
class UiSaves
{
public:
    explicit UiSaves(UiContext& context) : context_(context) {}

    /// Saves `bytes` to `slot` over `base` (the version the game read); when another device saved it first, shows both saves.
    SaveChoice save(const std::string& slot, const std::string& bytes, const std::optional<std::string>& base, const std::string& name);
    /// Two saves of `slot`: this device's `bytes` and the server's `current`.
    SaveChoice chooseSave(const std::string& slot, const std::string& bytes, const FileVersion& current, const std::string& name);
    std::vector<ResolvedSave> resolveMergedSaves();
    void resolvePlatformSaveConflict(const PlatformSaveConflict& conflict);

private:
    SaveCard card(const std::string& label, const std::string& savedAt, std::int64_t sizeBytes, const std::string& slot, const std::optional<std::string>& bytes) const;

    UiContext& context_;
};
}  // namespace krtu::detail
