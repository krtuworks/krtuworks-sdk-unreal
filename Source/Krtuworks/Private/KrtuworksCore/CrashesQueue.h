#pragma once

#include <string>
#include <utility>
#include <vector>

#include "Api.h"

namespace krtu::detail
{
/// The crash reports kept on this device until the server has them, one stored record per report under the owner's prefix:
/// {reportId, madeAt, body, and once sent: crashId, wants, screenshot, replay}.
class CrashesQueue
{
public:
    CrashesQueue(const Resolved& opts, KeyValueStore& store) : opts_(opts), store_(store) {}

    int count(const std::string& who);
    /// Keeps a new report for `who`.
    void add(const std::string& who, const std::string& reportId, const Json& record);
    /// The reports of `who`, oldest first, as (store key, record).
    std::vector<std::pair<std::string, Json>> waiting(const std::string& who);
    void save(const std::string& key, const Json& record);
    void remove(const std::string& key);
    /// `from`'s reports go to `to`.
    void move(const std::string& from, const std::string& to);
    void drop(const std::string& who);

private:
    std::string prefix(const std::string& who) const;

    const Resolved& opts_;
    KeyValueStore& store_;
};
}  // namespace krtu::detail
