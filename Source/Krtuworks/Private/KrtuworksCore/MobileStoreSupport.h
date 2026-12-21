#pragma once

#include <string>

#include "Api.h"

namespace krtu::detail::storesupport
{
constexpr const char* subscriptionType = "SUBSCRIPTION";

/// A failure that is no answer: the request may or may not have arrived.
bool noAnswer(const Error& err);
/// A failure that does not settle what was asked: no answer, a busy or broken server, a gateway's page where the server's answer should be,
/// credentials that could not be had, a refusal that can lift. A purchase the store has charged stays pending for it, never failed.
/// Anything else the server said for good, and `context_changed` (the player left), is not unsettled.
bool unsettled(const Error& err);
std::string pathOf(const std::string& purchaseId, const char* action);
/// The store transaction a proof names, unique across stores.
std::string transactionKey(const StoreProof& proof);
bool purchaseWaitsOnStore(const std::string& status);
}  // namespace krtu::detail::storesupport
