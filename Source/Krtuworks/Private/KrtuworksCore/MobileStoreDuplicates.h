#pragma once

#include <functional>
#include <mutex>
#include <set>
#include <string>

#include "Api.h"

namespace krtu::detail
{
/// The handler told (once per purchase and launch) when a purchase was sold twice and the player can ask the store for a refund.
class MobileStoreDuplicates
{
public:
    void setDuplicateHandler(std::function<void(const std::string& owner, const Purchase&)> handler);
    void tellDuplicate(const std::string& owner, const Purchase& purchase);

private:
    std::mutex handlerMutex_;
    std::function<void(const std::string&, const Purchase&)> duplicate_;
    std::set<std::string> told_;
};
}  // namespace krtu::detail
