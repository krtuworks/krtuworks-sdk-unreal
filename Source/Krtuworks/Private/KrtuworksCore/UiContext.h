#pragma once

#include <cstdint>
#include <map>
#include <mutex>
#include <optional>
#include <string>

#include "KrtuworksCore/Client.h"
#include "KrtuworksCore/Ui.h"

namespace krtu::detail
{
/// Thrown by UiContext::ask when the host could not show the screen or it was dismissed: nobody answered.
struct UiHostClosed
{
};

/// What every screen flow of a UiController reads: the client, the host, the options (normalized by the controller)
/// and the lock that lets one flow run at a time. It owns nothing; the controller outlives it.
class UiContext
{
public:
    UiContext(Client& client, UiHost& host, const UiOptions& options) : client_(client), host_(host), options_(options) {}
    UiContext(const UiContext&) = delete;
    UiContext& operator=(const UiContext&) = delete;

    Client& client() const { return client_; }
    UiHost& host() const { return host_; }
    const UiOptions& options() const { return options_; }
    /// One screen flow at a time; a flow that starts another (the reminder's Link, the age screen's sign-in) holds it already.
    std::recursive_mutex& flow() { return flow_; }

    /// The game's sentence for `key`, else the English one, with `{name}` filled from `vars`.
    std::string t(const std::string& key, const std::map<std::string, std::string>& vars = {}) const;
    /// A platform's display name (`STEAM` is Steam); the code itself when it has none.
    std::string platformName(const std::string& platform) const;
    std::int64_t nowMs() const;
    int offsetAt(std::int64_t unixMs) const;
    std::optional<std::string> playerSubject() const;
    /// The player who opened a save screen is the one who answers it; otherwise their bytes or choice would reach another account.
    void assertSamePlayer(const std::optional<std::string>& owner) const;

    /// Shows `screen`, takes the answer and closes the screen; throws UiHostClosed when nobody answered.
    UiAnswer ask(const UiScreen& screen) const;

private:
    Client& client_;
    UiHost& host_;
    const UiOptions& options_;
    std::recursive_mutex flow_;
};
}  // namespace krtu::detail
