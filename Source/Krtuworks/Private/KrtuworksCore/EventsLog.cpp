#include "EventsLog.h"

#include <algorithm>
#include <cstdio>
#include <map>
#include <set>

#include "Infrastructure.h"

namespace krtu::detail
{
namespace
{
/// Records sent to `prepend` per stored record.
constexpr std::size_t prependPart = 500;

std::optional<std::int64_t> wholeNumber(const std::string& text)
{
    if (text.empty() || text.size() > 15) return std::nullopt;
    std::int64_t value = 0;
    for (const char c : text)
    {
        if (c < '0' || c > '9') return std::nullopt;
        value = value * 10 + (c - '0');
    }
    return value;
}

std::vector<std::string> splitOn(const std::string& text, char separator)
{
    std::vector<std::string> parts(1);
    for (const char c : text)
    {
        if (c == separator) parts.emplace_back();
        else parts.back().push_back(c);
    }
    return parts;
}

std::int64_t bytesOf(const std::vector<WireEvent>& events)
{
    std::int64_t total = 0;
    for (const auto& e : events) total += EventLog::sizeOf(e);
    return total;
}

Json eventsJson(const std::vector<WireEvent>& events)
{
    auto list = Json::array();
    for (const auto& e : events) list.push(e.toJson());
    return list;
}
}  // namespace

EventLog::EventLog(KeyValueStore& store, std::string queueKey) : store_(store), queueKey_(std::move(queueKey))
{
}

std::int64_t EventLog::sizeOf(const WireEvent& event)
{
    return static_cast<std::int64_t>(event.toJson().dump().size());
}

std::string EventLog::prefix() const
{
    return queueKey_ + ":p:";
}

std::string EventLog::keyOf(const std::string& id, int level, std::int64_t count, std::int64_t bytes) const
{
    return prefix() + id + ":" + std::to_string(level) + ":" + std::to_string(count) + ":" + std::to_string(bytes);
}

std::optional<EventChunk> EventLog::parse(const std::string& key) const
{
    const auto parts = splitOn(key.substr(prefix().size()), ':');
    if (parts.size() != 4 || parts[0].empty()) return std::nullopt;
    const auto level = wholeNumber(parts[1]);
    const auto count = wholeNumber(parts[2]);
    const auto bytes = wholeNumber(parts[3]);
    if (!level || !count || !bytes || *level > 1000) return std::nullopt;
    return EventChunk{key, parts[0], static_cast<int>(*level), *count, *bytes};
}

std::vector<EventChunk> EventLog::list()
{
    std::vector<EventChunk> chunks;
    for (const auto& key : store_.keys(prefix()))
        if (auto chunk = parse(key)) chunks.push_back(std::move(*chunk));
    std::sort(chunks.begin(), chunks.end(), [](const EventChunk& a, const EventChunk& b) { return a.id != b.id ? a.id < b.id : a.level < b.level; });
    return chunks;
}

void EventLog::put(const std::string& id, int level, const std::vector<WireEvent>& events)
{
    putJson(store_, keyOf(id, level, static_cast<std::int64_t>(events.size()), bytesOf(events)), eventsJson(events));
}

void EventLog::append(const std::vector<WireEvent>& events, const std::string& id)
{
    if (events.empty()) return;
    put(id, 0, events);
}

void EventLog::prepend(const std::vector<WireEvent>& events, int first)
{
    for (std::size_t i = 0; i < events.size(); i += prependPart)
    {
        const std::vector<WireEvent> part(events.begin() + static_cast<std::ptrdiff_t>(i), events.begin() + static_cast<std::ptrdiff_t>((std::min)(events.size(), i + prependPart)));
        char head[64];
        std::snprintf(head, sizeof head, "00000000-%04x-7000-8000-%012llx", static_cast<unsigned>(first + static_cast<int>(i / prependPart)), static_cast<unsigned long long>(nowMs()));
        put(head, 1, part);
    }
}

std::vector<WireEvent> EventLog::read(const EventChunk& chunk)
{
    std::vector<WireEvent> events;
    const auto json = getJson(store_, chunk.key);
    if (!json || !json->isArray()) return events;
    for (const auto& item : json->items())
        if (auto e = WireEvent::fromJson(item)) events.push_back(std::move(*e));
    return events;
}

void EventLog::remove(const std::vector<EventChunk>& chunks)
{
    for (const auto& c : chunks) store_.remove(c.key);
}

void EventLog::rewrite(const EventChunk& chunk, const std::vector<WireEvent>& events)
{
    put(chunk.id, chunk.level, events);
    store_.remove(chunk.key);
}

EventsRead EventLog::consume(const std::vector<EventChunk>& chunks, const std::function<EventVerdict(const WireEvent&)>& decide)
{
    EventsRead result;
    std::vector<std::function<void()>> steps;
    for (const auto& chunk : chunks)
    {
        const auto events = read(chunk);
        std::size_t used = 0;
        bool stopped = false;
        for (const auto& e : events)
        {
            const auto verdict = decide(e);
            if (verdict == EventVerdict::Stop)
            {
                stopped = true;
                break;
            }
            if (verdict == EventVerdict::Take) result.taken.push_back(e);
            else ++result.dropped;
            ++used;
        }
        if (used == events.size()) steps.emplace_back([this, chunk] { store_.remove(chunk.key); });
        else if (used > 0)
        {
            const std::vector<WireEvent> rest(events.begin() + static_cast<std::ptrdiff_t>(used), events.end());
            steps.emplace_back([this, chunk, rest] { rewrite(chunk, rest); });
        }
        if (stopped) break;
    }
    result.commit = [steps] {
        for (const auto& step : steps) step();
    };
    return result;
}

std::vector<EventChunk> EventLog::mergeGroup(const std::vector<EventChunk>& chunks)
{
    std::map<int, std::vector<EventChunk>> levels;
    for (const auto& c : chunks) levels[c.level].push_back(c);
    for (auto& level : levels)
    {
        if (level.second.size() < static_cast<std::size_t>(eventsMergeAt)) continue;
        level.second.resize(static_cast<std::size_t>(eventsMergeAt));
        return level.second;
    }
    return {};
}

std::vector<WireEvent> EventLog::readAll(const std::vector<EventChunk>& chunks)
{
    std::set<std::string> seen;
    std::vector<WireEvent> events;
    for (const auto& chunk : chunks)
        for (auto& e : read(chunk))
            if (seen.insert(e.id).second) events.push_back(std::move(e));
    return events;
}

void EventLog::compact()
{
    for (;;)
    {
        const auto group = mergeGroup(list());
        if (group.empty()) return;
        const auto events = readAll(group);
        std::int64_t bytes = 0;
        for (const auto& c : group) bytes += c.bytes;
        const auto key = keyOf(group.front().id, group.front().level + 1, static_cast<std::int64_t>(events.size()), bytes);
        putJson(store_, key, eventsJson(events));
        std::vector<EventChunk> old;
        for (const auto& c : group)
            if (c.key != key) old.push_back(c);
        remove(old);
    }
}
}  // namespace krtu::detail
