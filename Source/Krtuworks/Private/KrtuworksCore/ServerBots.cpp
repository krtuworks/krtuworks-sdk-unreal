#if (defined(UE_SERVER) && UE_SERVER) || WITH_EDITOR

#include "KrtuworksCore/ServerBots.h"

#include <regex>
#include <stdexcept>
#include <utility>

#include "Infrastructure.h"
#include "KrtuworksCore/Crypto.h"
#include "KrtuworksCore/Error.h"
#include "KrtuworksCore/Json.h"

namespace krtu
{
struct ServerBots::State
{
    std::shared_ptr<HttpTransport> http;
    std::string slug;
    ServerCredential credential;
    std::string idOrigin;
    std::string devOrigin;
    detail::Clock clock;
    std::mutex mutex;
    std::string token;
    std::int64_t tokenUntilMs = 0;
};

namespace
{
bool isUuidV7(const std::string& text)
{
    static const std::regex pattern("^[0-9a-fA-F]{8}-[0-9a-fA-F]{4}-7[0-9a-fA-F]{3}-[89abAB][0-9a-fA-F]{3}-[0-9a-fA-F]{12}$");
    return std::regex_match(text, pattern);
}

bool isAppSlug(const std::string& text)
{
    static const std::regex pattern("^[a-z0-9][a-z0-9-]{0,62}$");
    return std::regex_match(text, pattern);
}
}  // namespace

ServerBots::ServerBots(std::shared_ptr<HttpTransport> http, std::string slug, ServerCredential credential, std::string idOrigin, std::string devOrigin)
    : state_(std::make_unique<State>())
{
    if (!http) throw std::invalid_argument("ServerBots: no transport");
    if (!isAppSlug(slug)) throw std::invalid_argument("ServerBots: the app slug is not valid");
    if (credential.clientId.empty() || credential.clientSecret.empty()) throw std::invalid_argument("ServerBots: no server credential");
    while (!idOrigin.empty() && idOrigin.back() == '/') idOrigin.pop_back();
    while (!devOrigin.empty() && devOrigin.back() == '/') devOrigin.pop_back();
    state_->http = std::move(http);
    state_->slug = std::move(slug);
    state_->credential = std::move(credential);
    state_->idOrigin = std::move(idOrigin);
    state_->devOrigin = std::move(devOrigin);
}

ServerBots::~ServerBots() = default;

std::optional<std::string> ServerBots::drawIdOf(const Error& error)
{
    return error.details().getString("drawId");
}

BotDrawResult ServerBots::draw(const BotDrawInput& input)
{
    const std::string drawId = input.drawId.empty() ? detail::uuidV7() : input.drawId;
    if (input.count < 1 || input.count > 100) throw std::invalid_argument("draw: count is 1 to 100");
    if (input.exclude.size() > 500) throw std::invalid_argument("draw: at most 500 excluded subjects");
    if (!isUuidV7(drawId)) throw std::invalid_argument("draw: drawId is not a UUIDv7");
    try
    {
        Json body = Json::object({{"drawId", drawId}, {"count", input.count}});
        if (!input.exclude.empty())
        {
            Json list = Json::array();
            for (const auto& subject : input.exclude) list.push(subject);
            body["exclude"] = list;
        }
        const auto post = [&](bool fresh) {
            std::string access;
            {
                std::lock_guard<std::mutex> lock(state_->mutex);
                if (!fresh && !state_->token.empty() && state_->tokenUntilMs > detail::nowMs() + 60000) access = state_->token;
            }
            if (access.empty())
            {
                const std::string basic = base64(urlEncode(state_->credential.clientId) + ":" + urlEncode(state_->credential.clientSecret));
                auto call = detail::wire::form(state_->idOrigin + "/oidc/token", {{"grant_type", std::string("client_credentials")}, {"resource", state_->devOrigin}, {"scope", std::string("app:server")}});
                call.headers.set("authorization", "Basic " + basic);
                const auto answer = detail::wire::send(*state_->http, state_->clock, call);
                const auto value = answer.body().getString("access_token");
                if (answer.status != 200 || !value) throw detail::wire::errorOf(answer);
                const std::int64_t seconds = answer.body().getInt("expires_in").value_or(600);
                std::lock_guard<std::mutex> lock(state_->mutex);
                state_->token = *value;
                state_->tokenUntilMs = detail::nowMs() + seconds * 1000;
                access = *value;
            }
            HttpCall call;
            call.method = "POST";
            call.url = state_->devOrigin + "/v1/apps/" + state_->slug + "/bots/draw";
            call.body = body.dump();
            call.headers.set("authorization", "Bearer " + access);
            call.headers.set("content-type", "application/json");
            return detail::wire::send(*state_->http, state_->clock, call);
        };
        auto answer = post(false);
        if (answer.status == 401) answer = post(true);
        if (answer.status < 200 || answer.status >= 300) throw detail::wire::errorOf(answer);
        BotDrawResult result;
        result.drawId = drawId;
        const Json& json = answer.body();
        result.requested = static_cast<int>(json.getInt("requested").value_or(input.count));
        result.available = static_cast<int>(json.getInt("available").value_or(0));
        for (const auto& raw : json["bots"].items())
        {
            if (!raw.isObject()) continue;
            PoolBot bot;
            bot.subject = raw.getString("subject").value_or("");
            bot.username = raw.getString("username").value_or("");
            bot.picture = raw.getString("picture");
            bot.country = raw.getString("country").value_or("");
            bot.joinedOn = raw.getString("joinedOn").value_or("");
            result.bots.push_back(std::move(bot));
        }
        return result;
    }
    catch (const Error& err)
    {
        Json details = err.details();
        details["drawId"] = drawId;
        throw Error(err.code(), err.message(), err.status(), err.retryAfter(), details);
    }
}
}  // namespace krtu

#endif
