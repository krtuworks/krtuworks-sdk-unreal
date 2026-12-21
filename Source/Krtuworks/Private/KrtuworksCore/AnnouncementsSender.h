#pragma once

#include <cstdint>
#include <functional>
#include <mutex>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include "AnnouncementsBadges.h"
#include "AnnouncementsCopies.h"
#include "AnnouncementsModule.h"
#include "AnnouncementsQueue.h"
#include "AnnouncementsTiming.h"
#include "AnnouncementsWire.h"
#include "Api.h"
#include "Refusals.h"

namespace krtu::detail
{
/// Sends the queue's entries to the server in pieces and settles each by what the server says; keeps the wait the rate
/// limit and the deferred events ask for. `mutex_` guards the wait (`backoffUntil_`, `wakeAt_`) and is a leaf. A send
/// holds the queue's `send` lock for its whole run and takes the copy's and the shared settings' locks inside it.
class AnnouncementsSender
{
public:
    static constexpr std::int64_t deferredWaitMs = 10LL * 60LL * 1000LL;

    AnnouncementsSender(Api& api, AnnouncementsQueue& queue, AnnouncementsCopies& copies, AnnouncementsModule& module, AnnouncementsBadges& badges,
        AnnouncementsTiming& timing, const AnnouncementsWire& wire, std::function<std::optional<std::string>()> subject, std::function<bool()> stopped,
        std::function<void(const std::string&)> log);

    AnnouncementsFlushResult flush();
    /// A deferred event or the rate limit's wait is over: the next send is due.
    bool due();

private:
    AnnouncementsFlushResult sendFor(const std::string& owner, std::vector<std::string>& notes);
    std::vector<Json> pieceOf(const std::string& owner, const std::set<std::string>& answered, std::int64_t now, int eventsMax);
    /// Whether the failure ends this send (else the piece is made again, smaller or without the refused events).
    bool failed(const Error& err, const std::string& owner, const std::vector<Json>& piece, std::set<std::string>& answered, AnnouncementsFlushResult& result, std::vector<std::string>& notes);
    void settle(const std::string& owner, std::vector<Json>& piece, const Json& json, std::set<std::string>& answered, AnnouncementsFlushResult& result);
    void takeBadge(const std::string& owner, const Json& json, const AnnouncementsModule::Ticket& ticket, std::int64_t seq);
    std::optional<std::int64_t> nextWake(const std::string& owner);

    Api& api_;
    AnnouncementsQueue& queue_;
    AnnouncementsCopies& copies_;
    AnnouncementsModule& module_;
    AnnouncementsBadges& badges_;
    AnnouncementsTiming& timing_;
    const AnnouncementsWire& wire_;
    std::function<std::optional<std::string>()> subject_;
    std::function<bool()> stopped_;
    std::function<void(const std::string&)> log_;
    SingleFlight<AnnouncementsFlushResult> flushing_;
    /// Which event the server refuses for ever (a 500 that no wait changes): it goes after the others and is given up only when the server keeps taking others.
    Refusals isolation_{100};
    std::mutex mutex_;
    std::int64_t backoffUntil_ = 0;
    std::optional<std::int64_t> wakeAt_;
};
}  // namespace krtu::detail
