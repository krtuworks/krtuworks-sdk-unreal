#include "KrtuworksCore/Error.h"

#include <algorithm>
#include <iterator>
#include <utility>

#include "ContractData.h"

namespace krtu
{
Error::Error(std::string code, std::string message, int status, std::optional<double> retryAfter, Json details)
    : code_(std::move(code)),
      message_(std::move(message)),
      status_(status),
      retryAfter_(retryAfter),
      details_(details.isObject() ? std::move(details) : Json::object()),
      what_(code_ + ": " + message_)
{
}

bool Error::isWaitingCode(const std::string& code) noexcept
{
    return std::find(std::begin(contract::waitingCodes), std::end(contract::waitingCodes), code) != std::end(contract::waitingCodes);
}

bool Error::waiting() const
{
    if (isWaitingCode(code_)) return true;
    if (!authLayer_) return false;
    const auto description = details_.getString("description");
    return description && description->find("app_suspended") != std::string::npos;
}

void CancelToken::throwIfCancelled() const
{
    if (cancelled()) throw Cancelled();
}
}  // namespace krtu
