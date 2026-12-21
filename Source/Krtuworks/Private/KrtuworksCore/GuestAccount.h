#pragma once

#include <functional>
#include <string>

#include "Identity.h"
#include "Sessions.h"

namespace krtu::detail
{
/// A guest's own account calls (delete, cancel the deletion, the data copy), each proved by the device key: no e-mail,
/// no account site. No state and no lock of its own.
class GuestAccount
{
public:
    /// `flush` sends what waits, before an account is asked to be deleted.
    GuestAccount(const Resolved& opts, Identity& identity, HttpTransport& http, Clock& clock, SessionKeeper& sessions, std::function<void()> flush);

    /// Asks for the deletion; the date it will happen. The session ends (the player is leaving).
    std::string requestDeletion();
    std::string cancelDeletion();
    /// Asks for the data copy (`request`) or its download.
    Json dataExport(bool request);

private:
    Json call(const std::string& path, const std::string& purpose, FormFields fields);

    const Resolved& opts_;
    Identity& identity_;
    HttpTransport& http_;
    Clock& clock_;
    SessionKeeper& sessions_;
    std::function<void()> flush_;
};
}  // namespace krtu::detail
