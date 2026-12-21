#pragma once

#include "KrtuworksCore/Client.h"

#include "ClientServices.h"

namespace krtu
{
/// What a `Client` holds: the parts it is made of. Every file that defines calls of `Client` includes this and forwards to a part.
struct Client::Impl
{
    explicit Impl(Options options) : s(std::move(options)) {}

    detail::ClientServices s;
};
}  // namespace krtu
