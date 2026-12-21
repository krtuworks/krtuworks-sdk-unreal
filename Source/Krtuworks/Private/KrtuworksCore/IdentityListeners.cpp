#include "IdentityListeners.h"

#include "Infrastructure.h"

namespace krtu::detail
{
void IdentityListeners::add(Listener listener)
{
    std::lock_guard<std::mutex> lock(mutex_);
    listeners_.push_back(std::move(listener));
}

void IdentityListeners::emit(const IdentityChange& change)
{
    std::vector<Listener> listeners;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        listeners = listeners_;
    }
    for (const auto& listener : listeners)
    {
        try
        {
            listener(change);
        }
        catch (...)
        {
            // A listener's failure is the app's.
        }
    }
}

void IdentityListeners::setChanging(std::function<void(const PlayerTurn&)> changing)
{
    std::lock_guard<std::mutex> lock(mutex_);
    changing_ = std::move(changing);
}

void IdentityListeners::announceChanging(const PlayerTurn& leaving)
{
    std::function<void(const PlayerTurn&)> changing;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        changing = changing_;
    }
    if (!changing) return;
    try
    {
        changing(leaving);
    }
    catch (...)
    {
        // The player changes all the same.
    }
}

void IdentityListeners::setDeletedHandler(std::function<void(const std::string&)> handler)
{
    std::lock_guard<std::mutex> lock(mutex_);
    deletedHandler_ = std::move(handler);
}

void IdentityListeners::tellDeleted(const std::string& subject)
{
    std::function<void(const std::string&)> handler;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        handler = deletedHandler_;
    }
    if (handler) quietly([&handler, &subject] { handler(subject); });
}
}  // namespace krtu::detail
