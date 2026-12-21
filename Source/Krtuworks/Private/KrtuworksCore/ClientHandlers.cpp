#include "ClientHandlers.h"

namespace krtu::detail
{
ClientHandlers::ClientHandlers(Clock& clock) : clock_(clock)
{
}

void ClientHandlers::tellIdentityChanged(const IdentityChange& change) const
{
    const auto told = identityChanged.get();
    if (told) quietly([&told, &change] { told(change); });
}

bool ClientHandlers::tellBugFixed(const std::string& who, const BugReportView& report) const
{
    const auto handler = bugFixed.get();
    return handler && tellAbout(who, [&handler, &report] { return handler(report); });
}

bool ClientHandlers::tellCrashFixed(const std::string& who, const CrashIssueView& issue) const
{
    const auto handler = crashFixed.get();
    return handler && tellAbout(who, [&handler, &issue] { return handler(issue); });
}

void ClientHandlers::tellCrashedLate(const CrashedLastTime& crash) const
{
    const auto handler = crashedLate.get();
    if (handler) quietly([this, &handler, &crash] { tellAbout(crash.subject.value_or(anonOwner), [&handler, &crash] { handler(crash); }); });
}

void ClientHandlers::tellPlatformSaveConflict(const std::string& owner, const PlatformSaveConflict& conflict) const
{
    const auto handler = platformSaveConflict.get();
    if (handler) quietly([this, &owner, &handler, &conflict] { tellAbout(owner, [&handler, &conflict] { handler(conflict); }); });
}
}  // namespace krtu::detail
