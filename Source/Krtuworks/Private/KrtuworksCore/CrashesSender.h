#pragma once

#include <cstdint>
#include <map>
#include <mutex>
#include <string>

#include "CrashesContext.h"
#include "CrashesQueue.h"
#include "Refusals.h"

namespace krtu::detail
{
/// Sends the kept reports, oldest first: the report, then its picture and frames when the server asks. A report that fails waits its own time
/// (`mutex_` guards those waits and is a leaf).
class CrashesSender
{
public:
    CrashesSender(Api& api, const CrashesContext& context, CrashesQueue& queue) : api_(api), context_(context), queue_(queue) {}

    CrashFlushResult flush();
    void resetBackoff();

private:
    /// A refusal that drops the report (true: go on with the next) or a failure that keeps it with a wait (false: the flush stops).
    bool afterFailure(const Error& e, const std::string& key, const Json& w, std::int64_t now, CrashFlushResult& result);
    void sendFile(const Json& w, const std::string& part, const std::string& owner, CrashFlushResult& result);
    /// Sends the report `w` (made once, then its files); false when it is not due yet.
    bool sendOne(const std::string& key, Json w, const std::string& player, std::int64_t now, CrashFlushResult& result);
    void postReport(const std::string& key, Json& w, const std::string& player);
    void forgetWait(const std::string& reportId);

    Api& api_;
    const CrashesContext& context_;
    CrashesQueue& queue_;
    std::mutex mutex_;
    std::map<std::string, std::int64_t> waitUntil_;
    /// Which report the server refuses for ever (a 500 that no wait changes), so it does not hold up the others.
    Refusals refusals_{1};
};
}  // namespace krtu::detail
