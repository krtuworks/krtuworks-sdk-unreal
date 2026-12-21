#include "StudioServerLicence.h"

namespace krtu
{
Json StudioLicenceProof::toJson() const
{
    return Json::object({{"platform", platform}, {"proof", proof}});
}
}  // namespace krtu

namespace krtu::detail
{
namespace
{
constexpr const char* deviceProofPath = "/v1/me/device-proof";
}

StudioServerLicence::StudioServerLicence(const Resolved& opts, PlatformServices* services, Api& api, std::shared_ptr<IDeviceProofBridge> deviceProof)
    : opts_(opts), services_(services), api_(api), deviceProof_(std::move(deviceProof))
{
}

StudioLicenceProof StudioServerLicence::proof()
{
    const auto row = opts_.traits();
    if (row.ticket) return ticketProof(*row.ticket);
    if (row.deviceProof) return deviceProof();
    throw Error("licence_proof_unavailable", "This platform gives no proof of the player's platform.");
}

StudioLicenceProof StudioServerLicence::ticketProof(const PlatformTicket& row)
{
    if (services_ == nullptr) throw Error("licence_proof_unavailable", row.label + "'s module is not set up, so there is no licence ticket.");
    const auto ticket = services_->webApiTicketFor(identity);
    if (!ticket || ticket->empty()) throw Error("licence_proof_unavailable", row.label + " gave no licence ticket.");
    StudioLicenceProof made;
    made.platform = opts_.platform;
    made.proof = Json::object({{row.proofField, *ticket}});
    return made;
}

StudioLicenceProof StudioServerLicence::deviceProof()
{
    if (!deviceProof_) throw Error("licence_proof_unavailable", "This build gave the SDK no device proof bridge (deviceProofBridge).");
    const CancelToken none;
    const auto keyId = deviceProof_->keyId(none);
    PlayerCall call;
    call.method = "POST";
    call.json = Json::object({{"platform", opts_.platform}});
    if (keyId) (*call.json)["keyId"] = *keyId;
    const auto answer = api_.player(deviceProofPath, call).body();
    const auto challenge = answer.getString("challenge");
    if (!challenge || challenge->empty()) throw Error("invalid_response", "The server gave no device proof challenge.");
    const auto keyKnown = keyId ? answer.getBool("keyKnown") : std::nullopt;
    auto proof = deviceProof_->prove(*challenge, keyKnown, none);
    if (!proof.isObject()) throw Error("licence_proof_unavailable", "The device proof bridge gave no proof.");
    proof["challenge"] = *challenge;
    StudioLicenceProof made;
    made.platform = opts_.platform;
    made.proof = std::move(proof);
    return made;
}
}  // namespace krtu::detail
