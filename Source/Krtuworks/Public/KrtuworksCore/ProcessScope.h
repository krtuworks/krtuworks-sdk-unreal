#pragma once

#include "KrtuworksCore/Export.h"

#include <chrono>
#include <memory>
#include <string>

namespace krtu
{
/// A lock that is held: it is let go when this object is destroyed.
class KRTU_API ProcessHold
{
public:
    virtual ~ProcessHold() = default;
};

/// How far a secret store is shared. The identity lock (the section that makes the device key, spends a refresh token or completes a sign-in) is taken in
/// this process first, then through the scope of the store, so a second copy of the game on the same store waits instead of racing. A store names its
/// scope itself (KeyValueStore::processScope): a platform where the system runs one instance declares `single()`, a desktop shares a folder of files
/// (`sharedFolder`). A store that names none is read as `single()`.
class KRTU_API ProcessScope
{
public:
    virtual ~ProcessScope() = default;

    /// The longest a lock is waited for: more than a call that holds it (a token request) may take, so only a stuck holder runs it out.
    static constexpr std::chrono::milliseconds defaultWait{90000};

    /// One instance of the game runs against the store: nothing but the lock inside this process is needed.
    static std::shared_ptr<ProcessScope> single();
    /// Every process that uses `directory` (UTF-8) waits for the same lock files: a real lock of the operating system (LockFileEx on Windows, flock elsewhere),
    /// released when its holder ends, however it ends.
    static std::shared_ptr<ProcessScope> sharedFolder(const std::string& directory, std::chrono::milliseconds wait = defaultWait);

    /// The lock `name` in every process that shares the store; throws Error `secret_storage_unavailable` when it is not free in time. It is let go when the hold is destroyed.
    virtual std::unique_ptr<ProcessHold> take(const std::string& name) = 0;
};
}  // namespace krtu
