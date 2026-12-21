#include "MobileAdsPlumbing.h"

#include "MobileAdsSupport.h"

namespace krtu::detail
{
using adsupport::findPlacement;
using adsupport::formatsOf;
using adsupport::resultOf;
using adsupport::yes;

AdsPlumbing::AdsPlumbing(const Resolved& opts, Api& api, KeyValueStore& store, Identity& identity, SessionId sessionId, std::function<bool()> moduleOn, std::vector<std::shared_ptr<IAdsBridge>> bridges)
    : opts_(opts), api_(api), store_(store), identity_(identity), sessionId_(std::move(sessionId)), moduleOn_(std::move(moduleOn)), bridges_(std::move(bridges))
{
}

std::vector<AdCapability> AdsPlumbing::capabilities() const
{
    std::vector<AdCapability> out;
    for (const auto& b : bridges_) out.push_back(AdCapability{b->network(), formatsOf(*b)});
    return out;
}

IAdsBridge* AdsPlumbing::bridgeFor(const std::string& network) const
{
    if (network.empty()) return nullptr;
    for (const auto& b : bridges_)
    {
        if (b->network() == network) return b.get();
    }
    return nullptr;
}

bool AdsPlumbing::supports(const std::string& network, const std::string& format) const
{
    auto* found = bridgeFor(network);
    if (!found) return false;
    for (const auto& f : formatsOf(*found))
    {
        if (f == format) return true;
    }
    return false;
}

std::string AdsPlumbing::capabilityReport() const
{
    std::string out;
    for (const auto& c : capabilities())
    {
        if (!out.empty()) out += ";";
        out += c.network + ":";
        for (std::size_t i = 0; i < c.formats.size(); ++i) out += (i ? "+" : "") + c.formats[i];
    }
    return out;
}

std::optional<std::string> AdsPlumbing::notShowableReason(const AdsStatus& status, const std::string& placement, const std::string& format) const
{
    const auto* found = findPlacement(status, placement);
    if (!found) return std::string("placement_not_found");
    if (found->type != format) return std::string("wrong_format");
    if (found->unsupported || !supports(found->network, found->type)) return std::string("unsupported_network");
    if (!found->available) return std::string("not_available");
    return std::nullopt;
}

void AdsPlumbing::gate() const
{
    if (!opts_.game() || bridges_.empty()) throw Error("platform_not_supported", "Ads need a game with an ad network's bridge.", 422);
    if (!moduleOn_()) throw Error("module_disabled", "Ads are off in this app.", 403);
}

std::string AdsPlumbing::sessionId()
{
    const auto session = sessionId_(true);
    if (!session) throw Error("session_not_open", "Ads need an open session; none could be opened.", 422);
    return *session;
}

Answer AdsPlumbing::call(const std::string& path, const std::string& method, std::optional<Json> json, QueryFields query)
{
    const auto current = identity_.player();
    if (!current) throw Error("signed_out", "No player is signed in.");
    PlayerCall request;
    request.method = method;
    request.json = std::move(json);
    request.query = std::move(query);
    request.owner = current->subject;
    return api_.player(path, request);
}

AdResult AdsPlumbing::notShowable(const Answer& answer)
{
    return resultOf(AdOutcome::Unavailable, yes(answer.body()["replayed"]) ? "replayed_not_showable" : "no_show");
}

std::optional<Answer> AdsPlumbing::sendOnceMore(const std::string& path, const Json& body)
{
    for (int attempt = 0; attempt < 2; ++attempt)
    {
        try
        {
            return call(path, "POST", body);
        }
        catch (const Error& err)
        {
            if (err.status() != 0 || err.code() == "context_changed") throw;
        }
    }
    return std::nullopt;
}
}  // namespace krtu::detail
