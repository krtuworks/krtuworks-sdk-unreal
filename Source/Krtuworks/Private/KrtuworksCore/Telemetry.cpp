#include "Telemetry.h"

#include <cmath>
#include <stdexcept>

#include "Text.h"

namespace krtu::detail
{
namespace
{
}  // namespace

Telemetry::Telemetry(const Resolved& opts, EventQueue& events, BugReports& bugs, CrashReports& crashes, SessionKeeper& sessions, RemoteConfig& config, ProgressionTracker& levels,
                     PositionSampler& positions, Presence& presence, StatsConsent& consent)
    : opts_(opts), events_(events), bugs_(bugs), crashes_(crashes), sessions_(sessions), config_(config), levels_(levels), positions_(positions), presence_(presence), consent_(consent)
{
}

bool Telemetry::allowed(const std::string& module) const
{
    return !consent_.optedOut() && !config_.switchForBuild() && config_.moduleOn(module);
}

bool Telemetry::statisticsOn() const
{
    return !consent_.optedOut() && !config_.switchForBuild();
}

bool Telemetry::track(const std::string& type, const Json& data, const std::optional<EventPosition>& position, const std::optional<int>& schemaVersion)
{
    if (!isEventType(type)) throw std::invalid_argument("\"" + type + "\" is not an event type (a lowercase letter, then lowercase letters, digits and _; at most 64)");
    if (!data.isNull() && !data.isObject()) throw std::invalid_argument("an event's data is an object");
    if (!allowed(moduleOf(type))) return false;
    const auto session = sessions_.session();
    const auto made = events_.add(type, data.isObject() && !data.empty() ? std::optional<Json>(data) : std::nullopt, position, session ? std::optional<std::string>(session->id) : std::nullopt, schemaVersion);
    bugs_.noteEvent(made);
    crashes_.noteEvent(made);
    return true;
}

bool Telemetry::error(const std::string& message, const std::string& kind, const std::optional<std::string>& fingerprint, bool handled)
{
    bugs_.log("error " + message);
    crashes_.log("error " + message);
    const auto place = levels_.inPlay();
    auto data = Json::object({{"kind", kind}, {"message", clipText(message, 500)}, {"handled", handled}});
    if (fingerprint) data["fingerprint"] = clipText(*fingerprint, 100);
    if (place && place->world && !place->world->empty()) data["world"] = *place->world;
    if (place && !place->level.empty()) data["level"] = place->level;
    return track("error", data, std::nullopt, std::nullopt);
}

void Telemetry::log(const std::string& message)
{
    bugs_.log(message);
    crashes_.log(message);
}

std::optional<std::string> Telemetry::levelLabel() const
{
    const auto place = levels_.inPlay();
    if (!place) return std::nullopt;
    std::string joined;
    for (const auto& part : {place->world.value_or(""), place->level, place->part.value_or("")})
        if (!part.empty()) joined += (joined.empty() ? "" : "/") + part;
    if (joined.empty()) return std::nullopt;
    return joined;
}

void Telemetry::levelStart(const LevelRef& level)
{
    if (!opts_.game()) return;
    levels_.start(level);
    quietly([this] { presence_.onLevelStart(); });
}

void Telemetry::levelFinish(const std::string& outcome, const std::optional<double>& score)
{
    if (opts_.game()) levels_.finish(outcome, score);
}

void Telemetry::levelCheckpoint(const std::string& name)
{
    if (opts_.game()) levels_.checkpoint(name);
}

void Telemetry::levelRestart()
{
    if (opts_.game()) levels_.restart();
}

bool Telemetry::death(const std::string& cause, const std::optional<std::string>& enemy, const std::optional<EventPosition>& position)
{
    if (!opts_.game()) return false;
    const auto place = levels_.noteDeath();
    auto data = Json::object({{"cause", cause}});
    if (enemy) data["enemy"] = *enemy;
    if (place && place->world && !place->world->empty()) data["world"] = *place->world;
    if (place && !place->level.empty()) data["level"] = place->level;
    return track("death", data, position, std::nullopt);
}

bool Telemetry::samplePosition(const EventPosition& position)
{
    if (!opts_.game()) return false;
    if ((position.space != "world" && position.space != "screen") || position.area.empty()) throw std::invalid_argument("position is {space: world|screen, area, x, y, z?}");
    if (!std::isfinite(position.x) || !std::isfinite(position.y) || !std::isfinite(position.z.value_or(0))) throw std::invalid_argument("position x, y and z are finite numbers");
    const auto seconds = positions_.due(sessions_.activeSeconds());
    if (!seconds) return false;
    const auto place = levels_.inPlay();
    auto data = Json::object({{"seconds", *seconds}});
    if (place && place->world && !place->world->empty()) data["world"] = *place->world;
    if (place && !place->level.empty()) data["level"] = place->level;
    return track("position_sample", data, position, std::nullopt);
}
}  // namespace krtu::detail
