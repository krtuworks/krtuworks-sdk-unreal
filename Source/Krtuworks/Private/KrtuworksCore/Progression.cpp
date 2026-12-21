#include "Progression.h"

#include <algorithm>
#include <cmath>

namespace krtu::detail
{
namespace
{
std::string progressionRefOf(const LevelRef& level)
{
    return level.world.value_or("") + std::string(1, '\0') + level.level + std::string(1, '\0') + level.part.value_or("");
}

Json progressionPlace(const LevelRef& level, const std::string& action)
{
    auto place = Json::object({{"level", level.level}});
    if (level.world && !level.world->empty()) place["world"] = *level.world;
    if (level.part && !level.part->empty()) place["part"] = *level.part;
    place["action"] = action;
    return place;
}
}  // namespace

ProgressionTracker::ProgressionTracker(KeyValueStore& store, std::string clientId, std::function<std::string()> owner, std::function<std::int64_t()> activeSeconds, std::function<void(const Json&)> emit)
    : store_(store), clientId_(std::move(clientId)), owner_(std::move(owner)), activeSeconds_(std::move(activeSeconds)), emit_(std::move(emit))
{
}

std::string ProgressionTracker::key() const
{
    return keyOf(owner_());
}

std::string ProgressionTracker::keyOf(const std::string& owner) const
{
    return "krtu:" + clientId_ + ":levels:" + owner;
}

std::optional<ProgressionTracker::Attempt>& ProgressionTracker::ownedLocked() const
{
    if (!current_) return current_;
    const auto who = owner_();
    if (current_->owner == who) return current_;
    if (current_->owner == anonOwner) current_->owner = who;
    else current_.reset();
    return current_;
}

Json ProgressionTracker::times(const Attempt& attempt, Json into) const
{
    const double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - attempt.since).count();
    into["attempt"] = attempt.number;
    into["seconds"] = std::round(seconds * 10) / 10;
    into["activeSeconds"] = (std::max)(static_cast<std::int64_t>(0), activeSeconds_() - attempt.activeAtStart);
    into["deaths"] = attempt.deaths;
    return into;
}

void ProgressionTracker::start(const LevelRef& level)
{
    finish("quit", std::nullopt);
    const auto countsKey = key();
    const auto reference = progressionRefOf(level);
    std::int64_t number = 0;
    {
        // The count of attempts is read and written back under the section of every copy of the game on this store: two copies never give one number twice.
        const auto held = NamedLocks::take(countsKey + ":lock", store_);
        auto counts = getJson(store_, countsKey).value_or(Json::object());
        if (!counts.isObject()) counts = Json::object();
        number = counts.getInt(reference).value_or(0) + 1;
        counts[reference] = number;
        putJson(store_, countsKey, counts);
    }
    {
        std::lock_guard<std::mutex> lock(mutex_);
        current_ = Attempt{level, owner_(), number, std::chrono::steady_clock::now(), activeSeconds_(), 0};
    }
    auto data = progressionPlace(level, "start");
    data["attempt"] = number;
    emit_(data);
}

void ProgressionTracker::finish(const std::string& action, const std::optional<double>& score)
{
    std::optional<Attempt> attempt;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        ownedLocked().swap(attempt);
    }
    if (!attempt) return;
    auto data = times(*attempt, progressionPlace(attempt->level, action));
    if (score) data["score"] = *score;
    emit_(data);
}

void ProgressionTracker::checkpoint(const std::string& name)
{
    std::optional<Attempt> attempt;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        attempt = ownedLocked();
    }
    if (!attempt) return;
    auto data = times(*attempt, progressionPlace(attempt->level, "checkpoint"));
    data["checkpoint"] = name;
    emit_(data);
}

void ProgressionTracker::restart()
{
    std::optional<Attempt> attempt;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        ownedLocked().swap(attempt);
    }
    if (!attempt) return;
    emit_(times(*attempt, progressionPlace(attempt->level, "restart")));
    start(attempt->level);
}

std::optional<LevelRef> ProgressionTracker::noteDeath()
{
    std::lock_guard<std::mutex> lock(mutex_);
    if (!ownedLocked()) return std::nullopt;
    ++current_->deaths;
    return current_->level;
}

std::optional<LevelRef> ProgressionTracker::inPlay() const
{
    std::lock_guard<std::mutex> lock(mutex_);
    if (!ownedLocked()) return std::nullopt;
    return current_->level;
}
}  // namespace krtu::detail
