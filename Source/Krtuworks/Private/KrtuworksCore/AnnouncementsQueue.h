#pragma once

#include <cstdint>
#include <functional>
#include <mutex>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include "AnnouncementsCopies.h"
#include "AnnouncementsTickets.h"
#include "AnnouncementsTiming.h"
#include "AnnouncementsWire.h"

namespace krtu::detail
{
/// What the player did, kept on the device until the server has it: one stored entry per event, under the player's
/// copy key. The named lock `<prefix>lock` makes one change of the entries at a time (across clients on one store);
/// `mutex_` only guards `lastMade_` and is a leaf.
class AnnouncementsQueue
{
public:
    struct Deps
    {
        /// The player's statistics choice as this device knows it, and its version.
        std::function<std::pair<bool, std::optional<std::int64_t>>()> consent;
        /// Asks for a send soon.
        std::function<void()> sendSoon;
        std::function<void(const std::string&)> log;
    };

    static constexpr std::size_t capacity = 100;

    AnnouncementsQueue(KeyValueStore& store, AnnouncementsCopies& copies, AnnouncementsTickets& tickets, AnnouncementsTiming& timing, const AnnouncementsWire& wire, Deps deps);

    /// The queue entry the queue may lose when it is full: the oldest `offered`, else the oldest popup `seen` of an
    /// announcement with no close or click waiting. Nothing: none (a close or a click is never dropped for room).
    static std::optional<std::size_t> droppable(const std::vector<Json>& entries);

    /// The entries of `owner`, in the order they were made.
    std::vector<Json> entries(const std::string& owner);
    /// The ids `owner` has a close or a click waiting for.
    std::set<std::string> closing(const std::string& owner);
    void add(const std::string& owner, const std::string& id, const std::string& type, const std::string& surface, const std::string& impressionId,
        std::int64_t at, std::optional<std::int64_t> seenAt);
    void save(const std::string& owner, const Json& entry);
    void remove(const std::string& owner, const std::string& entryId);
    /// One send of `owner`'s entries at a time.
    SharedLock lockSend(const std::string& owner);
    /// `from`'s entries go to `to` (marked as moved), `from`'s queue is emptied.
    void move(const std::string& from, const std::string& to);
    void drop(const std::string& owner);

private:
    std::string prefix(const std::string& owner) const;
    std::int64_t nextMadeMs(std::int64_t now);

    KeyValueStore& store_;
    AnnouncementsCopies& copies_;
    AnnouncementsTickets& tickets_;
    AnnouncementsTiming& timing_;
    const AnnouncementsWire& wire_;
    Deps deps_;
    std::mutex mutex_;
    std::int64_t lastMade_ = 0;
};
}  // namespace krtu::detail
