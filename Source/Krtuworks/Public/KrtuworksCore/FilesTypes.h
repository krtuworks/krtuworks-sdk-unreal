#pragma once

#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <vector>

#include "KrtuworksCore/Export.h"
#include "KrtuworksCore/Json.h"

namespace krtu
{
struct KRTU_API FileVersion
{
    std::string id;
    std::string slot;
    std::optional<std::string> device;
    std::int64_t generation = 0;
    std::int64_t sizeBytes = 0;
    std::string sha256;
    std::optional<std::string> platform;
    std::optional<std::string> build;
    std::string savedAt;
    bool fromMerge = false;
    /// The platform whose cloud this copy came from (STEAM): it waits as a slot's `conflict` for the player's choice.
    std::optional<std::string> platformCloud;
    /// Set by Client::saveSettings when the write waits for its turn (a slot is written at most every 30 seconds): the
    /// content is kept on the device and sent later, the newest of the slot first; `id` is empty until then.
    bool queued = false;

    static FileVersion fromJson(const Json& json);
};

struct KRTU_API SlotView
{
    std::string key;
    /// SAVE, PROFILE, SETTINGS or DEVICE_SETTINGS.
    std::string kind;
    std::string name;
    bool retired = false;
    /// The SDK copies the slot to the platform's cloud (Steam Cloud) where the game runs on one; never DEVICE_SETTINGS.
    bool platformMirror = false;
    std::optional<FileVersion> file;
    /// A merged account's version or the platform cloud's copy (`platformCloud`), waiting for the player's choice.
    std::optional<FileVersion> conflict;
    std::vector<FileVersion> devices;

    static SlotView fromJson(const Json& json);
};

/// The platform cloud's copy of a SAVE or PROFILE slot differs from the server's and nothing tells which is newer
/// (the first time this device compares them, or both moved): it waits on the server for the player's choice. The
/// game shows both (times, sizes, its own summary of `platformData`) and calls Client::resolveFile with the one to
/// keep and `server.id`; the kept bytes then go to both sides.
struct KRTU_API PlatformSaveConflict
{
    std::string slot;
    /// The slot's current version.
    FileVersion server;
    /// The platform cloud's copy, waiting in the slot (`platformCloud` set).
    FileVersion platform;
    /// The platform copy's bytes when they are still the ones on the platform; nothing otherwise.
    std::optional<std::string> platformData;
};

struct KRTU_API SlotList
{
    std::vector<SlotView> slots;
    std::map<std::string, std::int64_t> limits;

    static SlotList fromJson(const Json& json);
};

struct KRTU_API FileRead
{
    std::string bytes;
    /// A save of this slot started on this device while the read ran: the read is older than what the player has here.
    bool newerLocalSave = false;
    /// The version read: its id is the base of the next save (nothing when it is a similar device's file).
    std::optional<std::string> versionId;
    std::int64_t generation = 0;
    std::string sha256;
    std::string savedAt;
    /// A similar device's DEVICE_SETTINGS: a starting point, not this device's own.
    bool similarDevice = false;
};

/// DEVICE_SETTINGS: this device's id and description, so a new device starts from the closest one's.
struct KRTU_API SaveDevice
{
    std::string id;
    std::map<std::string, std::string> info;
};

struct KRTU_API ResumedUpload
{
    std::string uploadId;
    std::string slot;
    /// saved, refused, waiting, or replaced (a newer save of the slot took its place).
    std::string outcome;
    std::optional<std::string> code;
};

struct KRTU_API WaitingSave
{
    std::string uploadId;
    std::string slot;
    std::int64_t savedAt = 0;
};
}  // namespace krtu
