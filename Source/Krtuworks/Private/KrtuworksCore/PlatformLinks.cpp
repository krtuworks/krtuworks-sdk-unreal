#include "PlatformLinks.h"

namespace krtu::detail
{
PlatformLinks::PlatformLinks(Api& api, SessionKeeper& sessions) : api_(api), sessions_(sessions)
{
}

std::optional<PlatformLink> PlatformLinks::current() const
{
    const auto session = sessions_.session();
    return session ? session->platformLink : std::nullopt;
}

std::string PlatformLinks::openSessionId()
{
    const auto session = sessions_.session();
    if (!session) throw Error("session_required", "The call needs an open session: the platform account is the one this session proved.");
    return session->id;
}

std::vector<PlatformLink> PlatformLinks::list()
{
    const auto answer = api_.player("/v1/me/platform-links", PlayerCall());
    std::vector<PlatformLink> out;
    const auto& links = answer.body()["links"];
    if (links.isArray())
    {
        for (const auto& item : links.items())
        {
            if (const auto link = SessionKeeper::linkOf(item)) out.push_back(*link);
        }
    }
    return out;
}

PlatformLink PlatformLinks::answerConsent(const std::string& provider, const std::string& platformAccountId, bool allow)
{
    const auto id = openSessionId();
    PlayerCall call;
    call.method = "POST";
    call.json = Json::object({{"platform", provider}, {"platformAccountId", platformAccountId}, {"allow", allow}, {"sessionId", id}});
    const auto answer = api_.player("/v1/me/platform-links/consent", call);
    const auto after = SessionKeeper::linkOf(answer.body()["platformLink"]);
    if (!after) throw Error("unknown", "The server's answer carried no platform link.");
    sessions_.setPlatformLink(id, *after);
    return *after;
}

bool PlatformLinks::remove(const std::string& provider, const std::string& platformAccountId)
{
    const auto id = openSessionId();
    PlayerCall call;
    call.method = "POST";
    call.json = Json::object({{"platform", provider}, {"platformAccountId", platformAccountId}, {"sessionId", id}});
    return api_.player("/v1/me/platform-links/remove", call).body().getBool("removed") == std::optional<bool>(true);
}
}  // namespace krtu::detail
