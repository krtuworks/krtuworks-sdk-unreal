#pragma once

#include <exception>
#include <functional>
#include <initializer_list>
#include <string>

#include "KrtuworksCore/Store.h"

namespace krtu::detail
{
/// Data this device keeps for a player. Whoever keeps some says here, once, what becomes of it at the three moments the data's owner
/// changes, and is added to the one list the lifecycle walks (`ClientServices::owners`): a part that is missing from the list is a part
/// whose data outlives its player, and the deletion test over a client with everything filled in finds it.
class OwnerData
{
public:
    virtual ~OwnerData() = default;
    /// What was made before anybody signed in (the anonymous owner's) belongs to the first player.
    virtual void adoptAnonymous(const std::string& player) = 0;
    /// `previous` was merged into `current`: what waits for the old account goes to the one it went into, or stays as it is.
    virtual void merged(const std::string& previous, const std::string& current) = 0;
    /// The account is gone: nothing of it is kept or sent again.
    virtual void deleted(const std::string& owner) = 0;
};

/// Runs `step` for every item, also when one throws; the first exception is rethrown after the last item. What a deleted account left is
/// tried key by key: one key the store refuses must not leave the keys and the parts behind it.
template <class Range, class Step>
void eachOf(const Range& items, Step step)
{
    std::exception_ptr first;
    for (const auto& item : items)
    {
        try
        {
            step(item);
        }
        catch (...)
        {
            if (!first) first = std::current_exception();
        }
    }
    if (first) std::rethrow_exception(first);
}

/// Runs every step, also when one throws; the first exception is rethrown after the last step.
inline void allOf(std::initializer_list<std::function<void()>> steps)
{
    eachOf(steps, [](const std::function<void()>& step) { step(); });
}

/// Removes every key of `store` that starts with `prefix`, each key tried also when another one failed.
inline void removeUnder(KeyValueStore& store, const std::string& prefix)
{
    eachOf(store.keys(prefix), [&store](const std::string& key) { store.remove(key); });
}
}  // namespace krtu::detail
