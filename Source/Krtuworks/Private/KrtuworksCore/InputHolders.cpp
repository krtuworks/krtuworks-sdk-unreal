#include "InputHolders.h"

#include <algorithm>

namespace krtu::detail
{
InputHolders::Change InputHolders::take(const void* holder)
{
    const bool first = holders_.empty();
    holders_.erase(std::remove(holders_.begin(), holders_.end(), holder), holders_.end());
    holders_.push_back(holder);
    return {first ? Step::Grab : Step::Hand, holder};
}

InputHolders::Change InputHolders::release(const void* holder)
{
    const auto found = std::find(holders_.begin(), holders_.end(), holder);
    if (found == holders_.end())
    {
        return {};
    }
    const bool newest = found + 1 == holders_.end();
    holders_.erase(found);
    if (holders_.empty())
    {
        return {Step::Restore, nullptr};
    }
    return newest ? Change{Step::Hand, holders_.back()} : Change{};
}
}  // namespace krtu::detail
