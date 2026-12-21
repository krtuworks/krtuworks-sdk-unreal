#include "CrashesSender.h"

#include "KrtuworksCore/Crypto.h"

namespace krtu::detail
{
namespace
{
constexpr std::int64_t retryMs = 60000;

bool reportRefused(const Error& e)
{
    if (e.waitsForLater()) return false;
    return e.status() == 400 || e.status() == 413 || e.code() == "report_id_reused";
}

bool fileRefused(const Error& e)
{
    if (e.waitsForLater() || e.code() == "app_transferring") return false;
    const int s = e.status();
    return s == 400 || s == 404 || s == 409 || s == 411 || s == 413 || s == 415;
}

std::int64_t waitMs(const Error& e)
{
    if (e.retryAfter()) return static_cast<std::int64_t>(*e.retryAfter() * 1000);
    if (e.waiting()) return queueLongWaitMs;
    return retryMs;
}
}  // namespace

void CrashesSender::resetBackoff()
{
    std::lock_guard<std::mutex> lock(mutex_);
    waitUntil_.clear();
}

void CrashesSender::forgetWait(const std::string& reportId)
{
    std::lock_guard<std::mutex> lock(mutex_);
    waitUntil_.erase(reportId);
}

bool CrashesSender::afterFailure(const Error& e, const std::string& key, const Json& w, std::int64_t now, CrashFlushResult& result)
{
    const auto reportId = *w.getString("reportId");
    if (!w.getString("crashId") && reportRefused(e))
    {
        queue_.remove(key);
        result.dropped.push_back(CrashDropped{reportId, e.code(), "report"});
        return true;
    }
    if (e.status() == 500 && !e.authLayer())
    {
        // An error of the server's own: this report goes after the others, and is given up only when the server keeps taking others.
        if (refusals_.refused({reportId}) == Refusal::GiveUp)
        {
            queue_.remove(key);
            result.dropped.push_back(CrashDropped{reportId, e.code(), w.getString("crashId") ? (w.contains("screenshot") && w["wants"].getBool("screenshot").value_or(false) ? "screenshot" : "replay") : "report"});
            return true;
        }
        {
            std::lock_guard<std::mutex> lock(mutex_);
            waitUntil_[reportId] = now + retryMs;
        }
        if (!result.stoppedBy) result.stoppedBy = e.code();
        return true;
    }
    if (e.code() != "context_changed")
    {
        std::lock_guard<std::mutex> lock(mutex_);
        waitUntil_[reportId] = now + waitMs(e);
    }
    result.stoppedBy = e.code();
    return false;
}

void CrashesSender::sendFile(const Json& w, const std::string& part, const std::string& owner, CrashFlushResult& result)
{
    PlayerCall put;
    put.method = "PUT";
    put.owner = owner;
    if (part == "screenshot")
    {
        put.body = fromBase64(w["screenshot"].getString("bytes").value_or(""));
        put.headers.set("content-type", w["screenshot"].getString("type").value_or("image/jpeg"));
    }
    else
    {
        auto frames = Json::array();
        for (const auto& f : w["replay"].items()) frames.push(Json::object({{"at", f.getString("at").value_or("")}, {"image", f.getString("image").value_or("")}}));
        put.json = Json::object({{"frames", frames}});
    }
    try
    {
        api_.player("/v1/me/crashes/" + urlEncode(*w.getString("crashId")) + "/" + part, put);
    }
    catch (const Error& e)
    {
        // The report is in: a picture it already has is done, one refused for good is let go.
        if (!fileRefused(e)) throw;
        if (e.code() != part + "_exists") result.dropped.push_back(CrashDropped{*w.getString("reportId"), e.code(), part});
    }
}

void CrashesSender::postReport(const std::string& key, Json& w, const std::string& player)
{
    PlayerCall post;
    post.method = "POST";
    post.json = w["body"];
    post.owner = player;
    const auto answer = api_.player("/v1/me/crashes", post);
    const auto& report = answer.body()["report"];
    const auto id = report.getString("id");
    if (!id) throw Error("invalid_answer", "The server answered without the report.");
    w["crashId"] = *id;
    w["wants"] = Json::object({{"screenshot", report["wants"].getBool("screenshot").value_or(false)}, {"replay", report["wants"].getBool("replay").value_or(false)}});
    if ((w.contains("screenshot") && w["wants"].getBool("screenshot").value_or(false)) || (w.contains("replay") && w["wants"].getBool("replay").value_or(false)))
        queue_.save(key, w);
}

bool CrashesSender::sendOne(const std::string& key, Json w, const std::string& player, std::int64_t now, CrashFlushResult& result)
{
    const auto reportId = *w.getString("reportId");
    {
        std::lock_guard<std::mutex> lock(mutex_);
        const auto until = waitUntil_.find(reportId);
        if (until != waitUntil_.end() && until->second > now) return true;
    }
    try
    {
        if (!w.getString("crashId")) postReport(key, w, player);
        const bool wantsShot = w["wants"].getBool("screenshot").value_or(false);
        const bool wantsReplay = w["wants"].getBool("replay").value_or(false);
        if (w.contains("screenshot") && wantsShot)
        {
            sendFile(w, "screenshot", player, result);
            w.erase("screenshot");
            if (w.contains("replay") && wantsReplay) queue_.save(key, w);
        }
        if (w.contains("replay") && wantsReplay) sendFile(w, "replay", player, result);
        queue_.remove(key);
        forgetWait(reportId);
        refusals_.served({reportId});
        result.sent += 1;
    }
    catch (const Error& e)
    {
        return afterFailure(e, key, w, now, result);
    }
    catch (const std::exception& other)
    {
        // Not the SDK's own failure: read as no answer, the report stays.
        return afterFailure(Error("network_error", other.what()), key, w, now, result);
    }
    return true;
}

CrashFlushResult CrashesSender::flush()
{
    CrashFlushResult result;
    const auto player = context_.subject();
    if (!player) return result;
    const auto now = nowMs();
    {
        std::lock_guard<std::mutex> lock(mutex_);
        for (auto it = waitUntil_.begin(); it != waitUntil_.end();)
        {
            if (it->second <= now) it = waitUntil_.erase(it);
            else ++it;
        }
    }
    for (auto& [key, w] : queue_.waiting(*player))
        if (!sendOne(key, std::move(w), *player, now, result)) return result;
    return result;
}
}  // namespace krtu::detail
