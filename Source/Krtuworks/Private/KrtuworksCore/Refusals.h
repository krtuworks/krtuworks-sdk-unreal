#pragma once

#include <cstddef>
#include <cstdint>
#include <map>
#include <mutex>
#include <string>
#include <vector>

namespace krtu::detail
{
/// What to do after a request was refused with an error of the server's own (a 500): wait and send the same again, send fewer at once, leave the item
/// for last, or give it up.
enum class Refusal
{
    Retry,
    Split,
    Park,
    GiveUp
};

/// Keeps one item the server refuses for ever from blocking the others of a queue, without ever dropping an item because the server was down. Repeated
/// refusals of a request of several items cut how many go in one request (and answers bring it back); one item refused alone is sent after the others;
/// it is given up only when the server took another item of the queue after its last refusal and refuses it again, so a server that is simply down never
/// costs an item. What happened is counted in order, so "after" never depends on a clock's resolution. One mutex guards it and is a leaf.
class Refusals
{
public:
    /// `most`: how many items one request may carry. `keeps`: the queue never gives an item up (progress): a refused item waits behind the others, held for a
    /// growing pause (up to an hour).
    explicit Refusals(std::size_t most, bool keeps = false);

    /// Whether `id` is held back for a pause after being refused alone (only in a queue that keeps its items).
    bool held(const std::string& id, std::int64_t nowMs) const;
    /// Whether `id` was refused alone before: it goes after the items that were not.
    bool suspected(const std::string& id) const;
    /// The network is back or the player changed: nothing is held for its pause any more.
    void release();
    /// Items that left the queue some other way.
    void forget(const std::vector<std::string>& ids);

    /// How many items one request may carry now.
    std::size_t limit() const;
    /// The server took `ids` (any answer that settles them): it is up, and they are not suspected.
    void served(const std::vector<std::string>& ids);
    /// `ids` were sent in one request and the server refused it with an error of its own.
    Refusal refused(const std::vector<std::string>& ids);

private:
    struct Suspect
    {
        int fails = 0;
        std::int64_t at = 0;
    };

    mutable std::mutex mutex_;
    const std::size_t most_;
    const bool keeps_;
    std::map<std::string, std::int64_t> holds_;
    std::size_t cap_;
    int streak_ = 0;
    std::int64_t step_ = 0;
    std::int64_t okAt_ = 0;
    std::map<std::string, Suspect> suspects_;
};
}  // namespace krtu::detail
