#include "Events.h"

#include <algorithm>
#include <iterator>
#include <set>

#include "EventsIsolation.h"
#include "EventsLog.h"
#include "KrtuworksCore/Gzip.h"

namespace krtu::detail
{
namespace
{
constexpr std::size_t eventsMaxCount = 50000;
constexpr std::size_t eventsMaxBytes = 20u * 1024u * 1024u;
constexpr std::int64_t eventsMaxAgeMs = 30LL * 86400000LL;
constexpr std::size_t eventsBatchCount = 500;
constexpr std::size_t eventsSentLimit = 256u * 1024u;
/// Batches are built under this raw size and halved when gzip still overshoots the server's 256 KB.
constexpr std::size_t eventsRawLimit = 1500000;
/// The queue's own record keeps at most this many events in front; a larger older one is moved into stored records.
constexpr std::size_t eventsHeadMax = eventsBatchCount * 4;
/// Room the queue's own record (a head and a frozen batch) can take beyond the written records: the exact limit check starts this close.
constexpr std::int64_t eventsSlackCount = static_cast<std::int64_t>(eventsBatchCount) * 8;
constexpr std::int64_t eventsSlackBytes = static_cast<std::int64_t>(eventsRawLimit) * 4;
/// A queue over its limit is cut to this share of it, so the cut is not paid again at the next write.
constexpr double eventsCutTo = 0.95;

std::size_t eventsSizeOf(const WireEvent& e)
{
    return static_cast<std::size_t>(EventLog::sizeOf(e));
}

Json eventsBatchJson(const FrozenBatch& batch)
{
    auto events = Json::array();
    for (const auto& e : batch.events) events.push(e.toJson());
    auto json = Json::object({{"batchId", batch.batchId}, {"platform", batch.platform}, {"build", batch.build}, {"events", events}});
    if (batch.failures > 0) json["failures"] = batch.failures;
    return json;
}

std::optional<FrozenBatch> eventsBatchFrom(const Json& json)
{
    if (!json.isObject()) return std::nullopt;
    FrozenBatch batch;
    batch.batchId = json.getString("batchId").value_or("");
    batch.platform = json.getString("platform").value_or("");
    batch.build = json.getString("build").value_or("");
    for (const auto& item : json["events"].items())
    {
        if (auto e = WireEvent::fromJson(item)) batch.events.push_back(std::move(*e));
    }
    batch.failures = static_cast<int>(json.getInt("failures").value_or(0));
    if (batch.batchId.empty()) return std::nullopt;
    return batch;
}
}  // namespace

Json WireEvent::toJson() const
{
    auto json = Json::object({{"id", id}, {"type", type}, {"createdAt", createdAt}, {"launchId", launchId}, {"monotonicMs", monotonicMs}});
    if (serverOffsetMs) json["serverOffsetMs"] = *serverOffsetMs;
    if (sessionId) json["sessionId"] = *sessionId;
    if (build) json["build"] = *build;
    if (schemaVersion) json["schemaVersion"] = *schemaVersion;
    if (position) json["position"] = position->toJson();
    if (data) json["data"] = *data;
    return json;
}

std::optional<WireEvent> WireEvent::fromJson(const Json& json)
{
    if (!json.isObject()) return std::nullopt;
    WireEvent e;
    e.id = json.getString("id").value_or("");
    e.type = json.getString("type").value_or("");
    e.createdAt = json.getString("createdAt").value_or("");
    e.launchId = json.getString("launchId").value_or("");
    e.monotonicMs = json.getInt("monotonicMs").value_or(0);
    e.serverOffsetMs = json.getInt("serverOffsetMs");
    e.sessionId = json.getString("sessionId");
    e.build = json.getString("build");
    if (const auto version = json.getInt("schemaVersion")) e.schemaVersion = static_cast<int>(*version);
    if (const auto* position = json.find("position"); position != nullptr && position->isObject()) e.position = EventPosition::fromJson(*position);
    if (const auto* data = json.find("data"); data != nullptr && data->isObject()) e.data = *data;
    return e;
}

Json EventQueueState::toJson() const
{
    auto list = Json::array();
    for (const auto& e : pending) list.push(e.toJson());
    auto json = Json::object({{"pending", list}});
    if (batch) json["batch"] = eventsBatchJson(*batch);
    json["dropped"] = dropped;
    json["reported"] = reported;
    if (limit) json["limit"] = static_cast<std::int64_t>(*limit);
    if (!suspects.empty())
    {
        auto refused = Json::object();
        for (const auto& entry : suspects) refused[entry.first] = Json::object({{"fails", entry.second.fails}, {"at", entry.second.at}});
        json["suspects"] = refused;
    }
    if (okAt) json["okAt"] = *okAt;
    return json;
}

EventQueueState EventQueueState::fromJson(const Json& json)
{
    EventQueueState state;
    for (const auto& item : json["pending"].items())
    {
        if (auto e = WireEvent::fromJson(item)) state.pending.push_back(std::move(*e));
    }
    state.batch = eventsBatchFrom(json["batch"]);
    state.dropped = json.getInt("dropped").value_or(0);
    state.reported = json.getInt("reported").value_or(0);
    if (const auto kept = json.getInt("limit"); kept && *kept > 0) state.limit = static_cast<std::size_t>(*kept);
    for (const auto& entry : json["suspects"].members())
        state.suspects[entry.first] = EventSuspect{static_cast<int>(entry.second.getInt("fails").value_or(0)), entry.second.getInt("at").value_or(0)};
    state.okAt = json.getInt("okAt");
    return state;
}

EventQueue::EventQueue(const Resolved& opts, KeyValueStore& store, Clock& clock, Api& api, std::function<std::optional<std::string>()> subject)
    : opts_(opts), store_(store), clock_(clock), api_(api), subject_(std::move(subject))
{
}

std::string EventQueue::key(const std::string& owner) const
{
    return "krtu:" + opts_.clientId + ":events:" + owner;
}

EventLog EventQueue::logOf(const std::string& owner)
{
    return EventLog(store_, key(owner));
}

EventQueueState EventQueue::load(const std::string& owner)
{
    const auto json = getJson(store_, key(owner));
    return json ? EventQueueState::fromJson(*json) : EventQueueState();
}

EventQueueState EventQueue::loadAll(const std::string& owner)
{
    auto state = load(owner);
    auto log = logOf(owner);
    std::set<std::string> seen;
    for (const auto& e : state.pending) seen.insert(e.id);
    for (auto& e : log.readAll(log.list()))
        if (seen.insert(e.id).second) state.pending.push_back(std::move(e));
    return state;
}

void EventQueue::save(const std::string& owner, const EventQueueState& state)
{
    const bool bare = state.pending.empty() && !state.batch && state.dropped == state.reported;
    // The isolation memory of a queue that still holds stored records is kept with them.
    const bool keeps = bare && (state.limit || !state.suspects.empty()) && !logOf(owner).list().empty();
    if (bare && !keeps) store_.remove(key(owner));
    else putJson(store_, key(owner), state.toJson());
}

void EventQueue::erase(const std::string& owner)
{
    allOf({[&] { store_.remove(key(owner)); }, [&] { removeUnder(store_, key(owner) + ":p:"); }});
}

WireEvent EventQueue::add(const std::string& type, const std::optional<Json>& data, const std::optional<EventPosition>& position, const std::optional<std::string>& sessionId,
                          const std::optional<int>& schemaVersion)
{
    WireEvent made;
    made.id = uuidV7();
    made.type = type;
    const auto* moment = boundMoment();
    made.createdAt = moment ? moment->createdAt : isoNow();
    made.launchId = clock_.launchId();
    made.monotonicMs = moment ? moment->monotonicMs : clock_.monotonicMs();
    made.serverOffsetMs = clock_.serverOffsetMs();
    made.sessionId = sessionId;
    made.schemaVersion = schemaVersion;
    made.position = position;
    made.data = data;
    const auto owner = subject_().value_or(anon);
    std::lock_guard<std::mutex> lock(bufferMutex_);
    buffer_.emplace_back(owner, made);
    return made;
}

bool EventQueue::persistDue() const
{
    std::lock_guard<std::mutex> lock(bufferMutex_);
    return !buffer_.empty();
}

void EventQueue::persist()
{
    std::vector<std::pair<std::string, WireEvent>> taken;
    {
        std::lock_guard<std::mutex> lock(bufferMutex_);
        taken.swap(buffer_);
    }
    std::vector<std::pair<std::string, std::vector<WireEvent>>> groups;
    for (auto& entry : taken)
    {
        auto group = std::find_if(groups.begin(), groups.end(), [&entry](const auto& g) { return g.first == entry.first; });
        if (group == groups.end())
        {
            groups.emplace_back(entry.first, std::vector<WireEvent>());
            group = groups.end() - 1;
        }
        group->second.push_back(std::move(entry.second));
    }
    std::vector<std::pair<std::string, WireEvent>> unwritten;
    for (auto& group : groups)
    {
        auto lock = NamedLocks::take(key(group.first), store_);
        auto log = logOf(group.first);
        try
        {
            log.append(group.second, chunkId());
        }
        catch (...)
        {
            // The store refused the write (full, busy): the events stay in memory for the next persist.
            for (auto& e : group.second) unwritten.emplace_back(group.first, std::move(e));
            continue;
        }
        try
        {
            // Housekeeping after the events are safe: a failure here must not put them back in memory to be written twice.
            keepUp(group.first, log);
        }
        catch (...)
        {
            // The next write does it.
        }
    }
    if (unwritten.empty()) return;
    std::lock_guard<std::mutex> lock(bufferMutex_);
    buffer_.insert(buffer_.begin(), std::make_move_iterator(unwritten.begin()), std::make_move_iterator(unwritten.end()));
    if (buffer_.size() > eventsMaxCount) buffer_.erase(buffer_.begin(), buffer_.begin() + static_cast<std::ptrdiff_t>(buffer_.size() - eventsMaxCount));
}

void EventQueue::keepUp(const std::string& owner, EventLog& log)
{
    bool looked = false;
    {
        std::lock_guard<std::mutex> lock(adoptedMutex_);
        looked = adopted_.count(owner) > 0;
    }
    if (!looked)
    {
        auto state = load(owner);
        const auto dropped = state.dropped;
        trim(state);
        const bool spilled = spill(state, log);
        if (spilled || state.dropped != dropped) save(owner, state);
        std::lock_guard<std::mutex> lock(adoptedMutex_);
        adopted_.insert(owner);
    }
    log.compact();
    const auto chunks = log.list();
    std::int64_t count = 0;
    std::int64_t bytes = 0;
    for (const auto& c : chunks)
    {
        count += c.count;
        bytes += c.bytes;
    }
    if (count + eventsSlackCount <= static_cast<std::int64_t>(eventsMaxCount) && bytes + eventsSlackBytes <= static_cast<std::int64_t>(eventsMaxBytes)) return;
    shed(owner, log, chunks);
}

bool EventQueue::spill(EventQueueState& state, EventLog& log) const
{
    if (state.pending.size() <= eventsHeadMax) return false;
    log.prepend(std::vector<WireEvent>(state.pending.begin() + static_cast<std::ptrdiff_t>(eventsBatchCount), state.pending.end()), 0);
    state.pending.erase(state.pending.begin() + static_cast<std::ptrdiff_t>(eventsBatchCount), state.pending.end());
    return true;
}

void EventQueue::shed(const std::string& owner, EventLog& log, const std::vector<EventChunk>& chunks)
{
    auto state = load(owner);
    std::int64_t count = static_cast<std::int64_t>(state.pending.size());
    std::int64_t bytes = 0;
    for (const auto& e : state.pending) bytes += EventLog::sizeOf(e);
    if (state.batch)
    {
        count += static_cast<std::int64_t>(state.batch->events.size());
        for (const auto& e : state.batch->events) bytes += EventLog::sizeOf(e);
    }
    for (const auto& c : chunks)
    {
        count += c.count;
        bytes += c.bytes;
    }
    const auto maxCount = static_cast<std::int64_t>(eventsMaxCount);
    const auto maxBytes = static_cast<std::int64_t>(eventsMaxBytes);
    if (count <= maxCount && bytes <= maxBytes) return;
    auto needEvents = (std::max)(static_cast<std::int64_t>(0), count - static_cast<std::int64_t>(static_cast<double>(maxCount) * eventsCutTo));
    auto needBytes = (std::max)(static_cast<std::int64_t>(0), bytes - static_cast<std::int64_t>(static_cast<double>(maxBytes) * eventsCutTo));
    std::size_t cut = 0;
    std::int64_t dropped = 0;
    while (cut < state.pending.size() && (needEvents > 0 || needBytes > 0))
    {
        --needEvents;
        needBytes -= EventLog::sizeOf(state.pending[cut]);
        ++cut;
        ++dropped;
    }
    state.pending.erase(state.pending.begin(), state.pending.begin() + static_cast<std::ptrdiff_t>(cut));
    for (const auto& chunk : chunks)
    {
        if (needEvents <= 0 && needBytes <= 0) break;
        if ((needEvents <= 0 || chunk.count <= needEvents) && (needBytes <= 0 || chunk.bytes <= needBytes))
        {
            log.remove({chunk});
            needEvents -= chunk.count;
            needBytes -= chunk.bytes;
            dropped += chunk.count;
            continue;
        }
        auto taken = log.consume({chunk}, [&](const WireEvent& e) {
            if (needEvents <= 0 && needBytes <= 0) return EventVerdict::Stop;
            --needEvents;
            needBytes -= EventLog::sizeOf(e);
            return EventVerdict::Drop;
        });
        taken.commit();
        dropped += taken.dropped;
        break;
    }
    state.dropped += dropped;
    save(owner, state);
}

bool EventQueue::tooOld(const WireEvent& event, std::int64_t oldest) const
{
    const auto at = parseTimeMs(event.createdAt);
    return at && *at + event.serverOffsetMs.value_or(0) < oldest;
}

void EventQueue::trim(EventQueueState& state) const
{
    const auto oldest = clock_.serverNowMs() - eventsMaxAgeMs;
    const auto before = state.pending.size();
    state.pending.erase(std::remove_if(state.pending.begin(), state.pending.end(), [this, oldest](const WireEvent& e) { return tooOld(e, oldest); }), state.pending.end());
    std::size_t bytes = 0;
    std::size_t count = state.pending.size();
    for (const auto& e : state.pending) bytes += eventsSizeOf(e);
    if (state.batch)
    {
        for (const auto& e : state.batch->events) bytes += eventsSizeOf(e);
        count += state.batch->events.size();
    }
    std::size_t cut = 0;
    while (state.pending.size() > cut && (count > eventsMaxCount || bytes > eventsMaxBytes))
    {
        bytes -= eventsSizeOf(state.pending[cut]);
        --count;
        ++cut;
    }
    state.pending.erase(state.pending.begin(), state.pending.begin() + static_cast<std::ptrdiff_t>(cut));
    state.dropped += static_cast<std::int64_t>(before - state.pending.size());
}

int EventQueue::size(const std::string& owner)
{
    const auto state = load(owner);
    std::int64_t stored = 0;
    for (const auto& c : logOf(owner).list()) stored += c.count;
    std::size_t inMemory = 0;
    {
        std::lock_guard<std::mutex> lock(bufferMutex_);
        for (const auto& entry : buffer_) inMemory += entry.first == owner ? 1 : 0;
    }
    return static_cast<int>(static_cast<std::int64_t>(state.pending.size() + (state.batch ? state.batch->events.size() : 0) + inMemory) + stored);
}

void EventQueue::move(const std::string& from, const std::string& to)
{
    persist();
    if (from == to) return;
    const auto& first = from < to ? from : to;
    const auto& second = from < to ? to : from;
    auto firstLock = NamedLocks::take(key(first), store_);
    auto secondLock = NamedLocks::take(key(second), store_);
    auto source = loadAll(from);
    if (source.pending.empty() && !source.batch && source.dropped == source.reported) return;
    // The dropped count leaves the source before it reaches the target: a move cut short between the writes
    // loses it rather than says it twice.
    const auto unsaid = source.dropped - source.reported;
    if (unsaid > 0)
    {
        auto own = load(from);
        own.reported = own.dropped;
        save(from, own);
    }
    auto target = loadAll(to);
    // A move run again after it was cut short brings events the target holds already: they go once.
    std::set<std::string> held;
    for (const auto& e : target.pending) held.insert(e.id);
    if (target.batch)
    {
        for (const auto& e : target.batch->events) held.insert(e.id);
    }
    const auto fresh = [&held](const std::vector<WireEvent>& events) {
        std::vector<WireEvent> out;
        for (const auto& e : events)
        {
            if (held.count(e.id) == 0) out.push_back(e);
        }
        return out;
    };
    if (source.batch && (!target.batch || source.batch->batchId != target.batch->batchId))
    {
        if (target.batch)
        {
            const auto events = fresh(source.batch->events);
            target.pending.insert(target.pending.begin(), events.begin(), events.end());
        }
        else
        {
            target.batch = source.batch;
        }
    }
    const auto events = fresh(source.pending);
    target.pending.insert(target.pending.end(), events.begin(), events.end());
    target.dropped += (std::max)(static_cast<std::int64_t>(0), unsaid);
    trim(target);
    save(to, target);
    // What the target held in stored records is now in front of its queue, so those records go.
    auto targetLog = logOf(to);
    targetLog.remove(targetLog.list());
    erase(from);
}

FrozenTake EventQueue::freeze(EventQueueState& state, EventLog& log, std::size_t limit) const
{
    spill(state, log);
    const auto oldest = clock_.serverNowMs() - eventsMaxAgeMs;
    FrozenTake taken;
    std::vector<WireEvent> events;
    std::set<std::string> inBatch;
    std::size_t bytes = 0;
    std::int64_t aged = 0;
    // A record written twice by a cut-short rewrite holds events the batch has already: an id goes once.
    const auto decide = [&](const WireEvent& e) {
        if (tooOld(e, oldest))
        {
            ++aged;
            return EventVerdict::Drop;
        }
        const auto size = eventsSizeOf(e) + 1;
        if (events.size() >= limit || (!events.empty() && bytes + size > eventsRawLimit)) return EventVerdict::Stop;
        if (!inBatch.insert(e.id).second) return EventVerdict::Drop;
        events.push_back(e);
        bytes += size;
        return EventVerdict::Take;
    };
    std::size_t used = 0;
    bool stopped = false;
    for (const auto& e : state.pending)
    {
        if (decide(e) == EventVerdict::Stop)
        {
            stopped = true;
            break;
        }
        ++used;
    }
    state.pending.erase(state.pending.begin(), state.pending.begin() + static_cast<std::ptrdiff_t>(used));
    if (!stopped)
    {
        auto read = log.consume(log.list(), decide);
        taken.commit = std::move(read.commit);
    }
    state.dropped += aged;
    if (events.empty()) return taken;
    FrozenBatch batch;
    batch.batchId = uuidV7();
    batch.platform = opts_.platform;
    batch.build = opts_.build;
    batch.events = std::move(events);
    taken.batch = std::move(batch);
    return taken;
}

std::optional<WireEvent> EventQueue::droppedNotice(EventQueueState& state, bool errorsOn) const
{
    const auto unsaid = state.dropped - state.reported;
    if (unsaid <= 0) return std::nullopt;
    state.reported = state.dropped;
    if (!errorsOn) return std::nullopt;
    WireEvent notice;
    notice.id = uuidV7();
    notice.type = "error";
    notice.createdAt = isoNow();
    notice.launchId = clock_.launchId();
    notice.monotonicMs = clock_.monotonicMs();
    notice.data = Json::object({{"kind", "other"},
                                {"message", std::to_string(unsaid) + " events were dropped on this device: the queue was full or too old"},
                                {"fingerprint", "sdk.events_dropped"},
                                {"handled", true}});
    return notice;
}

FlushResult EventQueue::flush(bool errorsOn, int maxBatches)
{
    persist();
    FlushResult result;
    const auto owner = subject_();
    if (!owner)
    {
        result.stoppedBy = "signed_out";
        return result;
    }
    if (nowMs() < notBefore_.load())
    {
        result.stoppedBy = "waiting";
        return result;
    }
    std::size_t limit = eventsBatchCount;
    for (int round = 0; round < maxBatches; ++round)
    {
        std::optional<FrozenBatch> batch;
        {
            auto lock = NamedLocks::take(key(*owner), store_);
            auto state = load(*owner);
            if (!state.batch)
            {
                auto log = logOf(*owner);
                if (auto notice = droppedNotice(state, errorsOn)) log.append({std::move(*notice)}, chunkId());
                auto frozen = freeze(state, log, (std::min)(limit, state.limit.value_or(limit)));
                state.batch = std::move(frozen.batch);
                save(*owner, state);
                frozen.commit();
            }
            batch = state.batch;
        }
        if (!batch) return result;
        const auto outcome = sendBatch(*owner, *batch, result);
        if (outcome == "split")
        {
            limit = (std::max)(static_cast<std::size_t>(1), batch->events.size() / 2);
            continue;
        }
        if (outcome != "done")
        {
            result.stoppedBy = outcome;
            return result;
        }
        limit = eventsBatchCount;
    }
    return result;
}

std::string EventQueue::sendBatch(const std::string& owner, const FrozenBatch& batch, FlushResult& result)
{
    auto events = Json::array();
    for (const auto& e : batch.events) events.push(e.toJson());
    const auto text = Json::object({{"batchId", batch.batchId},
                                    {"platform", batch.platform},
                                    {"build", batch.build},
                                    {"sentAt", isoNow()},
                                    {"launchId", clock_.launchId()},
                                    {"monotonicMs", clock_.monotonicMs()},
                                    {"events", events}})
                          .dump();
    auto body = gzip(text);
    if (body.size() > eventsSentLimit && batch.events.size() > 1)
    {
        unfreeze(owner, batch);
        return "split";
    }
    Answer answer;
    try
    {
        PlayerCall call;
        call.method = "POST";
        call.body = std::move(body);
        call.headers.set("content-type", "application/json");
        call.headers.set("content-encoding", "gzip");
        call.owner = owner;
        answer = api_.player("/v1/events", call);
    }
    catch (const Error& err)
    {
        return failed(owner, batch, err);
    }
    backoffMs_.store(0);
    const auto& json = answer.body();
    std::set<std::string> retryIds;
    for (const auto& r : json["retry"].items()) retryIds.insert(r.getString("id").value_or(""));
    std::vector<std::pair<std::string, std::string>> rejected;
    for (const auto& r : json["rejected"].items()) rejected.emplace_back(r.getString("id").value_or(""), r.getString("code").value_or(""));
    {
        auto lock = NamedLocks::take(key(owner), store_);
        auto state = load(owner);
        if (state.batch && state.batch->batchId == batch.batchId)
        {
            std::vector<WireEvent> again;
            for (const auto& e : batch.events)
            {
                if (retryIds.count(e.id) > 0) again.push_back(e);
            }
            state.pending.insert(state.pending.begin(), again.begin(), again.end());
            state.batch.reset();
            acceptedBatch(state, batch, stamp(), !logOf(owner).list().empty());
            save(owner, state);
        }
    }
    result.sent += static_cast<int>(batch.events.size()) - static_cast<int>(retryIds.size()) - static_cast<int>(rejected.size());
    result.rejected.insert(result.rejected.end(), rejected.begin(), rejected.end());
    if (!retryIds.empty())
    {
        // `retry` is for now (the app's events of the day, a build cap): wait before the next batch.
        notBefore_.store(nowMs() + 60000);
        return "retry";
    }
    return "done";
}

void EventQueue::unfreeze(const std::string& owner, const FrozenBatch& batch)
{
    // A batch never taken by the server goes back to the front of the queue (only before any answer said otherwise).
    auto lock = NamedLocks::take(key(owner), store_);
    auto state = load(owner);
    if (!state.batch || state.batch->batchId != batch.batchId) return;
    state.pending.insert(state.pending.begin(), batch.events.begin(), batch.events.end());
    state.batch.reset();
    save(owner, state);
}

std::string EventQueue::failed(const std::string& owner, const FrozenBatch& batch, const Error& err)
{
    if (err.code() == "payload_too_large" && batch.events.size() > 1)
    {
        unfreeze(owner, batch);
        return "split";
    }
    if (err.code() == "batch_id_reused")
    {
        // The id was spent on other events (a store restored from another device): same events, new id.
        unfreeze(owner, batch);
        return "done";
    }
    // An error that came before the call (a refused refresh) or a refusal that can lift says nothing against the
    // batch: it stays frozen and goes again later.
    // An app that does not ship on this platform yet keeps the batch too: the events arrive once the platform is added.
    const bool notShippedYet = err.code() == "platform_not_registered";
    if ((err.status() == 400 || err.status() == 413) && !err.waitsForLater() && !notShippedYet)
    {
        // The batch itself can never be taken: drop it rather than block every later event.
        auto lock = NamedLocks::take(key(owner), store_);
        auto state = load(owner);
        if (state.batch && state.batch->batchId == batch.batchId)
        {
            state.dropped += static_cast<std::int64_t>(batch.events.size());
            state.batch.reset();
            save(owner, state);
        }
        return err.code();
    }
    if (err.status() == 500 && !err.authLayer() && !err.waiting() && !notShippedYet)
    {
        // An error of the server's own, not of the network or a busy gateway: after a few in a row the batch is cut to find what it chokes on.
        auto lock = NamedLocks::take(key(owner), store_);
        auto state = load(owner);
        auto log = logOf(owner);
        const bool others = !state.pending.empty() || !log.list().empty();
        const auto outcome = isolateFailure(state, batch, stamp(), others);
        // The event refused alone goes behind everything waiting; it is written before the batch that held it is let go.
        if (outcome == Isolation::Behind) log.append(batch.events, chunkId());
        save(owner, state);
        if (outcome != Isolation::Retry) return outcome == Isolation::Dropped ? "done" : "split";
    }
    const bool longWait = notShippedYet && !err.retryAfter();
    notBefore_.store(nowMs() + (longWait ? queueLongWaitMs : queueWaitMs(err, backoffMs_)));
    return err.code();
}

std::string EventQueue::chunkId()
{
    auto last = chunked_.load();
    std::int64_t next = 0;
    do
    {
        next = (std::max)(nowMs(), last + 1);
    } while (!chunked_.compare_exchange_weak(last, next));
    return uuidV7(next);
}

std::int64_t EventQueue::stamp()
{
    auto last = stamped_.load();
    std::int64_t next = 0;
    do
    {
        next = (std::max)(nowMs(), last + 1);
    } while (!stamped_.compare_exchange_weak(last, next));
    return next;
}

void EventQueue::resetBackoff()
{
    notBefore_.store(0);
    backoffMs_.store(0);
}

void EventQueue::drop(const std::string& owner)
{
    {
        std::lock_guard<std::mutex> lock(bufferMutex_);
        buffer_.erase(std::remove_if(buffer_.begin(), buffer_.end(), [&owner](const auto& entry) { return entry.first == owner; }), buffer_.end());
    }
    auto lock = NamedLocks::take(key(owner), store_);
    erase(owner);
}
}  // namespace krtu::detail
