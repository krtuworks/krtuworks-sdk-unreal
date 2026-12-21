#pragma once

#include <cstddef>
#include <functional>
#include <mutex>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include "Infrastructure.h"

namespace krtu::detail
{
/// The ids of the fixes the game was told for one kind of record (crash issues, bug reports), kept per player on the device.
/// A look reads the record and picks the fixes to tell under the named section, lets the section go, tells the game, and takes the
/// section again to record the ones the game took: no game code runs while the section is held. Within this process a fix being
/// told is claimed, so a second look (or a callback that looks again) never tells it twice; two copies of the game that look at the
/// same moment may each tell a fix once.
class ToldFixes
{
public:
    /// The most ids a record keeps.
    static constexpr std::size_t maxKept = 200;

    ToldFixes(KeyValueStore& store, std::function<std::string(const std::string&)> keyOf) : store_(store), keyOf_(std::move(keyOf)) {}

    /// This device keeps a record of the player's fixes from now on (an empty one when there is none).
    void keepRecord(const std::string& who);
    bool hasRecord(const std::string& who);
    void drop(const std::string& who);

    /// `newlyFixed(told)` gives `{fixed, told}` (the items to tell, the record as it should read); `idOf` names an item; `tellOne` hands one to the game
    /// (true when the game took it, false when no one listens: it waits for the next look). Nothing is told when `stillTheirs` is false.
    template <class Item, class Newly, class Id, class TellOne>
    void tell(const std::string& who, const std::function<bool()>& stillTheirs, Newly newlyFixed, Id idOf, TellOne tellOne)
    {
        const auto key = keyOf_(who);
        Claims claims(*this);
        std::vector<Item> fresh;
        {
            const auto lock = hold(who);
            const auto told = readTold(who);
            // Another player came in while the record was read: the fixes are theirs to hear when they are back.
            if (!stillTheirs()) return;
            const auto result = newlyFixed(told);
            // The first look of a player on this device only learns what was already fixed.
            if (!told)
            {
                writeTold(who, result.told);
                return;
            }
            for (const auto& item : result.fixed)
                if (claims.add(key + "\n" + idOf(item))) fresh.push_back(item);
        }
        std::vector<std::string> accepted;
        for (const auto& item : fresh)
        {
            bool heard = false;
            quietly([&] { heard = tellOne(item); });
            if (heard) accepted.push_back(idOf(item));
        }
        if (!accepted.empty()) record(who, accepted);
    }

private:
    /// The fixes this process is telling now; let go on every way out.
    class Claims
    {
    public:
        explicit Claims(ToldFixes& owner) : owner_(owner) {}
        Claims(const Claims&) = delete;
        Claims& operator=(const Claims&) = delete;
        ~Claims()
        {
            const std::lock_guard<std::mutex> lock(owner_.claimMutex_);
            for (const auto& id : ids_) owner_.telling_.erase(id);
        }
        bool add(const std::string& id)
        {
            const std::lock_guard<std::mutex> lock(owner_.claimMutex_);
            if (!owner_.telling_.insert(id).second) return false;
            ids_.push_back(id);
            return true;
        }

    private:
        ToldFixes& owner_;
        std::vector<std::string> ids_;
    };

    SharedLock hold(const std::string& who);
    std::optional<std::vector<std::string>> readTold(const std::string& who);
    void writeTold(const std::string& who, const std::vector<std::string>& ids);
    /// Adds `accepted` to the record as it is now (a record that was erased meanwhile stays erased).
    void record(const std::string& who, const std::vector<std::string>& accepted);

    KeyValueStore& store_;
    std::function<std::string(const std::string&)> keyOf_;
    std::mutex claimMutex_;
    std::set<std::string> telling_;
};
}  // namespace krtu::detail
