// The client's calls to the studio's own server: the narrow token, the player's calls with it, and the device's and the platform's proofs. Each forwards to a part
// (see Client.cpp).
#include "ClientImpl.h"

namespace krtu
{
std::string Client::studioServerToken()
{
    return impl_->s.studioCalls.token();
}

StudioAnswer Client::studioServerRequest(const std::string& url, const StudioRequest& request)
{
    return impl_->s.studioCalls.request(url, request);
}

StudioDeviceProof Client::studioDeviceProof(const std::string& challenge)
{
    return impl_->s.studioKey.proof(challenge);
}

std::string Client::studioDeviceId()
{
    return impl_->s.studioKey.deviceId();
}

StudioLicenceProof Client::studioLicenceProof()
{
    return impl_->s.studioLicence.proof();
}
}  // namespace krtu
