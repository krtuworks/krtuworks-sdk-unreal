#pragma once

#include <cstdint>
#include <optional>
#include <set>
#include <string>

#include "Api.h"

namespace krtu::detail
{
/// The shapes of the economy's server answers read into the SDK's values.
namespace eco
{
constexpr const char* defaultGroup = "default";

std::string text(const Json& value);
std::optional<std::string> textOrNothing(const Json& value);
int whole(const Json& value);
std::int64_t wholeLong(const Json& value);
std::optional<std::int64_t> wholeOrNothing(const Json& value);
Json wholeJson(const std::optional<std::int64_t>& value);
bool yes(const Json& value);
Json textJson(const std::optional<std::string>& value);
/// The group a stored fill belongs to: a record written before slot groups names none and is the default group's.
std::string groupOf(const Json& fill);
std::string slotKey(const std::string& group, int index);
const Json* slotsOfGroup(const Json& inventory, const std::string& group);
void replaceSlot(Json& inventory, const std::string& group, const Json& slot);
EconomySlot slotOf(const Json& raw, const std::string& group = defaultGroup);
EconomyWallet walletOf(const Json& raw);
EconomyCatalog catalogOf(const Json& raw);
/// The final statuses a purchase flow ends with.
bool purchaseFinal(const std::string& status);
/// A purchase still on its way (the server can still settle it by asking Steam).
bool purchaseInProgress(const std::string& status);
EconomyInventory inventoryOf(const Json& raw, bool stale, const std::set<std::string>& pendingSlots = {});
Purchase purchaseOf(const Json& raw);
}  // namespace eco

using eco::inventoryOf;
using eco::purchaseFinal;
using eco::purchaseInProgress;
using eco::purchaseOf;
}  // namespace krtu::detail
