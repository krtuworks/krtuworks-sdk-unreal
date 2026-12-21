#pragma once

#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <string>

#include "Api.h"

namespace krtu::detail
{
/// An upload written to the store before it is sent, so a relaunch finishes it with the same id.
struct PendingUpload
{
    std::string uploadId;
    std::string owner;
    std::string slot;
    std::optional<std::string> device;
    std::optional<std::string> base;
    /// Whether the save named a base (If-Match / If-None-Match: *); a resend sends exactly the same.
    bool conditional = false;
    std::string sha256;
    std::string bytes;
    std::optional<std::map<std::string, std::string>> deviceInfo;
    /// When it was made by the device's clock: what the server is told, never what orders the saves.
    std::int64_t savedAt = 0;
    /// Order of saves made in the same millisecond, before saves were numbered (only a save from such a version has it).
    std::int64_t seq = 0;
    /// The save's number in its lane (player, slot, device): above every earlier save's, kept on the device apart from the saves. None = made before saves were numbered.
    std::optional<std::int64_t> order;
    /// Version 2: when it was last sent is in its own key (none = never sent). An older record was sent when it was made.
    bool v2 = false;

    Json toJson() const;
    static std::optional<PendingUpload> fromJson(const Json& json);
};

/// What a lane's earlier save became, told to whoever asked (`replaced`, `saved`, `refused`) with the refusal's code.
using FilesTell = std::function<void(const PendingUpload&, const std::string& outcome, const std::optional<std::string>& code)>;
}  // namespace krtu::detail
