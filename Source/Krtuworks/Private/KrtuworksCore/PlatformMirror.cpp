#include "PlatformMirror.h"

#include <stdexcept>

namespace krtu::detail
{
PlatformMirror::PlatformMirror(const Resolved& opts, Api& api, KeyValueStore& store, SessionKeeper& sessions, RemoteConfig& config, PlatformServices* services, std::unique_ptr<StatMirror> statMirror,
                               std::unique_ptr<CloudMirror> cloudMirror, PlatformAccount& account, ProgressQueue& progress, ProgressApi& progressApi, LeaderboardReads& boards,
                               ClientHandlers& handlers, std::function<std::optional<std::string>()> subject, std::function<void()> scheduleFlush)
    : opts_(opts),
      api_(api),
      store_(store),
      sessions_(sessions),
      config_(config),
      services_(services),
      statMirror_(std::move(statMirror)),
      cloudMirror_(std::move(cloudMirror)),
      account_(account),
      progress_(progress),
      progressApi_(progressApi),
      boards_(boards),
      handlers_(handlers),
      subject_(std::move(subject)),
      scheduleFlush_(std::move(scheduleFlush))
{
}

void PlatformMirror::settleLink()
{
    const auto session = sessions_.session();
    if (!session || !session->platformLink) return;
    const auto& link = *session->platformLink;
    if (link.state == "PENDING_CONSENT" || link.state == "LIMIT" || link.state == "MISMATCH")
    {
        const auto handler = handlers_.platformLinkNotice.get();
        if (handler) handlers_.tellAbout(session->owner, [&handler, &link] { handler(link); });
        return;
    }
    if (link.state != "ACTIVE" || synced_.exchange(true)) return;
    quietly([this] { syncAchievements(); });
    quietly([this] { importScores(); });
    mirrorFiles(std::nullopt);
}

PlatformLink PlatformMirror::answerConsent(bool allow)
{
    const auto session = sessions_.session();
    if (!session || !session->platformLink || session->platformLink->state != "PENDING_CONSENT")
        throw Error("consent_not_pending", "No Steam account is waiting for the player's answer in this session.");
    const auto& link = *session->platformLink;
    PlayerCall call;
    call.method = "POST";
    call.json = Json::object({{"platform", link.platform}, {"platformAccountId", link.platformAccountId}, {"allow", allow}, {"sessionId", session->id}});
    const auto answer = api_.player("/v1/me/platform-links/consent", call);
    const auto after = SessionKeeper::linkOf(answer.body()["platformLink"]);
    if (!after) throw Error("unknown", "The server's answer carried no platform link.");
    sessions_.setPlatformLink(session->id, *after);
    if (after->state == "ACTIVE" && services_ != nullptr)
    {
        synced_.store(true);
        quietly([this] { syncAchievements(); });
        quietly([this] { importScores(); });
        mirrorFiles(std::nullopt);
    }
    return *after;
}

void PlatformMirror::importScores()
{
    PlatformStats* stats = services_ != nullptr ? services_->stats() : nullptr;
    const auto session = sessions_.session();
    const auto owner = subject_();
    if (stats == nullptr || !account_.mirroring() || !session || !owner || !config_.moduleOn("leaderboards")) return;
    const auto markerKey = "krtu:" + opts_.clientId + ":lbImported:" + *owner + ":" + session->platformLink->platformAccountId;
    auto imported = getJson(store_, markerKey).value_or(Json::object());
    bool queued = false;
    for (const auto& board : boards_.boards(std::nullopt))
    {
        const auto name = board.platformIds.find(opts_.platform);
        if (!board.importFromPlatform || name == board.platformIds.end() || imported.contains(board.key)) continue;
        std::int64_t score = 0;
        const auto read = stats->readOwnScore(name->second, score);
        if (read == PlatformScoreRead::failed) continue;
        if (read == PlatformScoreRead::found)
        {
            progress_.importScore(board.key, score);
            queued = true;
        }
        imported[board.key] = true;
        putJson(store_, markerKey, imported);
    }
    if (queued) scheduleFlush_();
}

PlatformSyncResult PlatformMirror::syncAchievements()
{
    if (services_ == nullptr) throw std::logic_error("no platform services were given (or this is not a game)");
    const auto session = sessions_.session() ? sessions_.session() : (opts_.sessions && config_.moduleOn("sessions") ? sessions_.open() : std::nullopt);
    auto unlocked = Json::array();
    for (const auto& id : services_->unlockedAchievements()) unlocked.push(id);
    PlayerCall call;
    call.method = "POST";
    auto body = Json::object({{"platform", opts_.platform}, {"build", opts_.build}, {"unlocked", unlocked}});
    std::map<std::string, StatPlatformId> statIds;
    if (statMirror_)
    {
        progressApi_.read();
        statIds = account_.statIds().value_or(statIds);
        auto held = Json::array();
        for (const auto& entry : statIds)
        {
            const auto value = statMirror_->read(entry.second);
            if (value) held.push(Json::object({{"id", entry.second.id}, {"value", *value}}));
        }
        body["stats"] = held;
    }
    if (session) body["sessionId"] = session->id;
    call.json = body;
    const auto answer = api_.player("/v1/me/progress/platform-sync", call);
    PlatformSyncResult result;
    for (const auto& id : answer.body()["unlockedHere"].items()) result.unlockedHere.push_back(id.isString() ? id.asString() : "");
    for (const auto& id : answer.body()["toPlatform"].items()) result.toPlatform.push_back(id.isString() ? id.asString() : "");
    for (const auto& id : answer.body()["toClear"].items()) result.toClear.push_back(id.isString() ? id.asString() : "");
    for (const auto& id : result.toPlatform) quietly([this, &id] { services_->unlockAchievement(id); });
    for (const auto& id : result.toClear) quietly([this, &id] { services_->clearAchievement(id); });
    for (const auto& key : answer.body()["statsImported"].items()) result.statsImported.push_back(key.isString() ? key.asString() : "");
    if (statMirror_)
    {
        std::map<std::string, StatPlatformId> byId;
        for (const auto& entry : statIds) byId[entry.second.id] = entry.second;
        for (const auto& item : answer.body()["statsToPlatform"].items())
        {
            const auto id = item.getString("id").value_or("");
            const auto value = item.getNumber("value");
            const auto found = byId.find(id);
            if (found == byId.end() || !value) continue;
            quietly([this, &found, &value] { statMirror_->set(found->second, *value); });
            result.statsToPlatform.push_back(id);
        }
        quietly([this] { statMirror_->store(true); });
    }
    return result;
}

void PlatformMirror::mirrorStats(const std::map<std::string, double>& values)
{
    if (!statMirror_ || values.empty() || !account_.mirroring()) return;
    const auto ids = account_.statIds();
    if (!ids) return;
    for (const auto& pair : values)
    {
        const auto found = ids->find(pair.first);
        if (found != ids->end()) statMirror_->set(found->second, pair.second);
    }
    statMirror_->store(false);
}

void PlatformMirror::storeStats(bool now)
{
    if (statMirror_) quietly([this, now] { statMirror_->store(now); });
}

std::optional<std::pair<std::string, SessionInfo>> PlatformMirror::cloudContext() const
{
    const auto session = sessions_.session();
    const auto owner = subject_();
    if (!cloudMirror_ || !session || !session->platformLink || session->platformLink->state != "ACTIVE" || !owner || !config_.moduleOn("cloudSave")) return std::nullopt;
    return std::make_pair(*owner, *session);
}

void PlatformMirror::mirrorFiles(const std::optional<std::string>& slot)
{
    const auto context = cloudContext();
    if (!context) return;
    quietly([&] { cloudMirror_->sync(context->first, context->second.platformLink->platformAccountId, context->second.id, slot); });
}

void PlatformMirror::mirrorAfterChoice(const std::string& slot)
{
    const auto context = cloudContext();
    if (!context) return;
    quietly([&] { cloudMirror_->afterChoice(context->first, context->second.platformLink->platformAccountId, context->second.id, slot); });
}

void PlatformMirror::sentSettings(const std::vector<std::string>& slots)
{
    for (const auto& slot : slots) mirrorFiles(slot);
}

void PlatformMirror::deleted(const std::string& owner)
{
    if (cloudMirror_) cloudMirror_->dropOwner(owner);
}

void PlatformMirror::forget()
{
    synced_.store(false);
}
}  // namespace krtu::detail
