#include "IdentityModel.h"

#include <stdexcept>

#include "KrtuworksCore/Crypto.h"
#include "KrtuworksCore/P256.h"

namespace krtu::detail
{
Json StoredTokens::toJson() const
{
    auto json = Json::object({{"kind", kind}, {"subject", subject}});
    if (username) json["username"] = *username;
    if (picture) json["picture"] = *picture;
    json["accessToken"] = accessToken;
    json["accessExpiresAt"] = accessExpiresAt;
    if (refreshToken) json["refreshToken"] = *refreshToken;
    json["via"] = via;
    if (signIn) json["signIn"] = *signIn;
    return json;
}

std::optional<StoredTokens> StoredTokens::fromJson(const Json& json)
{
    if (!json.isObject()) return std::nullopt;
    StoredTokens t;
    t.kind = json.getString("kind").value_or("guest");
    t.subject = json.getString("subject").value_or("");
    t.username = json.getString("username");
    t.picture = json.getString("picture");
    t.accessToken = json.getString("accessToken").value_or("");
    t.accessExpiresAt = json.getInt("accessExpiresAt").value_or(0);
    t.refreshToken = json.getString("refreshToken");
    t.via = json.getString("via").value_or("oidc");
    t.signIn = json.getString("signIn");
    return t;
}

Json IdentityMeta::toJson() const
{
    auto owners = Json::array();
    for (const auto& owner : waitingOwners) owners.push(owner);
    auto json = Json::object({{"epoch", epoch}, {"waitingOwners", owners}});
    if (guestRequest) json["guestRequest"] = Json::object({{"birthDate", guestRequest->birthDate}, {"acceptedTerms", guestRequest->acceptedTerms}});
    if (signedOutByPlayer) json["signedOutByPlayer"] = true;
    return json;
}

IdentityMeta IdentityMeta::fromJson(const Json& json)
{
    IdentityMeta meta;
    meta.epoch = json.getInt("epoch").value_or(0);
    for (const auto& owner : json["waitingOwners"].items())
    {
        if (owner.isString()) meta.waitingOwners.push_back(owner.asString());
    }
    const auto& request = json["guestRequest"];
    if (request.isObject()) meta.guestRequest = GuestRequest{request.getString("birthDate").value_or(""), request.getString("acceptedTerms").value_or("")};
    meta.signedOutByPlayer = json.getBool("signedOutByPlayer").value_or(false);
    return meta;
}

Json PendingSignIn::toJson() const
{
    auto json = Json::object({{"verifier", verifier}, {"nonce", nonce}, {"redirectUri", redirectUri}, {"epoch", epoch}, {"startedAt", startedAt}});
    if (carried) json["carried"] = *carried;
    return json;
}

std::optional<PendingSignIn> PendingSignIn::fromJson(const Json& json)
{
    if (!json.isObject()) return std::nullopt;
    PendingSignIn p;
    p.verifier = json.getString("verifier").value_or("");
    p.nonce = json.getString("nonce").value_or("");
    p.redirectUri = json.getString("redirectUri").value_or("");
    p.epoch = json.getInt("epoch").value_or(0);
    p.startedAt = json.getInt("startedAt").value_or(0);
    p.carried = json.getString("carried");
    return p;
}

DeviceKey DeviceKey::create()
{
    const auto d = p256::newPrivateKey();
    const auto point = p256::publicKey(d);
    DeviceKey k;
    k.d = base64Url(d);
    k.x = base64Url(point.first);
    k.y = base64Url(point.second);
    k.thumbprint = thumbprintOf(k.x, k.y);
    return k;
}

std::string DeviceKey::thumbprintOf(const std::string& xCoordinate, const std::string& yCoordinate)
{
    return base64Url(sha256("{\"crv\":\"P-256\",\"kty\":\"EC\",\"x\":\"" + xCoordinate + "\",\"y\":\"" + yCoordinate + "\"}"));
}

std::string DeviceKey::signProof(const std::string& nonce, const std::string& clientId, const std::string& purpose, std::int64_t iat) const
{
    const auto header = Json::object({{"alg", "ES256"}, {"typ", "krtu-device-key+jwt"}, {"jwk", Json::object({{"kty", "EC"}, {"crv", "P-256"}, {"x", x}, {"y", y}})}});
    const auto claims = Json::object({{"nonce", nonce}, {"client_id", clientId}, {"purpose", purpose}, {"key_thumbprint", thumbprint}, {"iat", iat}});
    const auto input = base64Url(header.dump()) + "." + base64Url(claims.dump());
    return input + "." + base64Url(p256::sign(fromBase64Url(d), input));
}

Json DeviceKey::toJson() const
{
    auto json = Json::object({{"d", d}, {"x", x}, {"y", y}, {"thumbprint", thumbprint}, {"known", known}});
    if (subject) json["subject"] = *subject;
    if (attempts > 0) json["attempts"] = attempts;
    return json;
}

std::optional<DeviceKey> DeviceKey::fromJson(const Json& json)
{
    if (!json.isObject()) return std::nullopt;
    DeviceKey k;
    k.d = json.getString("d").value_or("");
    k.x = json.getString("x").value_or("");
    k.y = json.getString("y").value_or("");
    k.thumbprint = json.getString("thumbprint").value_or("");
    k.known = json.getBool("known").value_or(false);
    k.subject = json.getString("subject");
    k.attempts = json.getInt("attempts").value_or(0);
    if (k.d.empty() || k.x.empty() || k.y.empty()) return std::nullopt;
    return k;
}

Json jwtClaims(const std::string& token)
{
    const auto first = token.find('.');
    const auto second = first == std::string::npos ? std::string::npos : token.find('.', first + 1);
    if (first == std::string::npos || second == std::string::npos || token.find('.', second + 1) != std::string::npos) throw Error("invalid_response", "Not a JWT.");
    std::optional<Json> claims;
    try
    {
        claims = Json::parse(fromBase64Url(std::string_view(token).substr(first + 1, second - first - 1)));
    }
    catch (const std::invalid_argument&)
    {
        throw Error("invalid_response", "Not a JWT.");
    }
    if (!claims || !claims->isObject()) throw Error("invalid_response", "Not a JWT.");
    return *claims;
}

std::vector<std::pair<std::string, std::string>> queryOf(const std::string& url)
{
    std::vector<std::pair<std::string, std::string>> q;
    const auto start = url.find('?');
    if (start == std::string::npos) return q;
    const auto end = url.find('#', start);
    const auto query = url.substr(start + 1, end == std::string::npos ? std::string::npos : end - start - 1);
    std::size_t at = 0;
    while (at <= query.size())
    {
        auto amp = query.find('&', at);
        if (amp == std::string::npos) amp = query.size();
        const auto part = query.substr(at, amp - at);
        if (!part.empty())
        {
            const auto eq = part.find('=');
            auto k = urlDecode(eq == std::string::npos ? part : part.substr(0, eq), true);
            auto v = eq == std::string::npos ? std::string() : urlDecode(part.substr(eq + 1), true);
            bool replaced = false;
            for (auto& entry : q)
            {
                if (entry.first == k)
                {
                    entry.second = v;
                    replaced = true;
                }
            }
            if (!replaced) q.emplace_back(std::move(k), std::move(v));
        }
        at = amp + 1;
    }
    return q;
}

namespace
{
std::optional<std::string> modelStateOf(const std::string& url)
{
    for (const auto& [key, value] : queryOf(url))
        if (key == "state") return value;
    return std::nullopt;
}
}  // namespace

bool returnBelongsTo(const std::string& openedUrl, const std::string& returnedUrl)
{
    const auto opened = modelStateOf(openedUrl);
    const auto returned = modelStateOf(returnedUrl);
    return !opened || !returned || *opened == *returned;
}

std::string refusalWhy(const Error& err)
{
    auto description = err.details().getString("description");
    return description ? *description : err.message();
}
}  // namespace krtu::detail
