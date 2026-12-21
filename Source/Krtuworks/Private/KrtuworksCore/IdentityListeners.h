#pragma once

#include <functional>
#include <mutex>
#include <string>
#include <vector>

#include "KrtuworksCore/Types.h"

namespace krtu::detail
{
/// Who hears the identity: the listeners of every change, the one that runs just before another player takes over,
/// and the one that hears an account is gone. One mutex, `mutex_`, guards the three lists and nothing else; every call
/// copies what it needs and calls out after the mutex is released, so a listener may call back into the identity.
class IdentityListeners
{
public:
    using Listener = std::function<void(const IdentityChange&)>;

    void add(Listener listener);
    /// Listeners hear every change on the thread that made it; a listener's failure is the app's.
    void emit(const IdentityChange& change);

    void setChanging(std::function<void(const PlayerTurn& leaving)> changing);
    /// Runs the changing handler for the leaving player (its failure does not stop the change).
    void announceChanging(const PlayerTurn& leaving);

    void setDeletedHandler(std::function<void(const std::string&)> handler);
    /// The deleted-account handler hears `subject` (its failure is swallowed).
    void tellDeleted(const std::string& subject);

private:
    std::mutex mutex_;
    std::vector<Listener> listeners_;
    std::function<void(const PlayerTurn&)> changing_;
    std::function<void(const std::string&)> deletedHandler_;
};
}  // namespace krtu::detail
