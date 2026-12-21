#include "EconomyFlights.h"

#include <algorithm>
#include <cstdio>
#include <sstream>

namespace krtu::detail
{
std::int64_t EconomyFlights::begin(const std::string& owner)
{
    const auto key = keys_.of(owner);
    const auto now = opts_.wallClockMs();
    const auto lock = keys_.lock(owner);
    const auto stored = store_.get(key + ":seq");
    const auto parsed = stored ? Json::parse(*stored) : std::nullopt;
    const std::int64_t next = (parsed && parsed->isInteger() ? parsed->asInt() : 0) + 1;
    store_.set(key + ":seq", std::to_string(next));
    auto flights = load(key);
    flights.erase(std::remove_if(flights.begin(), flights.end(), [now](const Record& f) { return now - f.at >= lifetimeMs; }), flights.end());
    for (auto& other : flights) other.overlapped = true;
    flights.push_back({next, now, flights.size() > 0, false});
    save(key, flights);
    return next;
}

std::vector<EconomyFlights::Record> EconomyFlights::load(const std::string& key)
{
    std::vector<Record> out;
    const auto stored = store_.get(key + ":flights");
    if (!stored) return out;
    std::stringstream lines(*stored);
    std::string item;
    while (std::getline(lines, item, ';'))
    {
        Record record;
        char o = '0';
        char w = '0';
        if (std::sscanf(item.c_str(), "%lld:%lld:%c:%c", reinterpret_cast<long long*>(&record.seq), reinterpret_cast<long long*>(&record.at), &o, &w) == 4)
        {
            record.overlapped = o == '1';
            record.wrote = w == '1';
            out.push_back(record);
        }
    }
    return out;
}

void EconomyFlights::save(const std::string& key, const std::vector<Record>& flights)
{
    if (flights.empty())
    {
        store_.remove(key + ":flights");
        return;
    }
    std::string text;
    for (const auto& f : flights) text += std::to_string(f.seq) + ":" + std::to_string(f.at) + ":" + (f.overlapped ? "1" : "0") + ":" + (f.wrote ? "1" : "0") + ";";
    store_.set(key + ":flights", text);
}

EconomyFlights::Verdict EconomyFlights::finish(const std::string& owner, std::int64_t seq, bool succeeded)
{
    const auto lock = keys_.lock(owner);
    return leave(owner, seq, succeeded);
}

EconomyFlights::Verdict EconomyFlights::leave(const std::string& owner, std::int64_t seq, bool succeeded)
{
    const auto key = keys_.of(owner);
    auto flights = load(key);
    Verdict verdict{true, true};
    for (const auto& f : flights)
        if (f.seq == seq) verdict = {f.overlapped, f.wrote};
    flights.erase(std::remove_if(flights.begin(), flights.end(), [seq](const Record& f) { return f.seq == seq; }), flights.end());
    if (succeeded)
        for (auto& f : flights) f.wrote = true;
    save(key, flights);
    return verdict;
}
}  // namespace krtu::detail
