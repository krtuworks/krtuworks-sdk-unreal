// The client's calls about what the player does and what goes wrong: events, levels, errors, bug and crash reports, the
// statistics choice. Each forwards to a part (see Client.cpp).
#include "ClientImpl.h"

namespace krtu
{
bool Client::track(const std::string& type, const Json& data, const std::optional<EventPosition>& position, const std::optional<int>& schemaVersion)
{
    return impl_->s.telemetry.track(type, data, position, schemaVersion);
}

void Client::levelStart(const LevelRef& level)
{
    impl_->s.telemetry.levelStart(level);
}

void Client::levelComplete(const std::optional<double>& score)
{
    impl_->s.telemetry.levelFinish("complete", score);
}

void Client::levelFail(const std::optional<double>& score)
{
    impl_->s.telemetry.levelFinish("fail", score);
}

void Client::levelQuit()
{
    impl_->s.telemetry.levelFinish("quit", std::nullopt);
}

void Client::levelCheckpoint(const std::string& name)
{
    impl_->s.telemetry.levelCheckpoint(name);
}

void Client::levelRestart()
{
    impl_->s.telemetry.levelRestart();
}

bool Client::death(const std::string& cause, const std::optional<std::string>& enemy, const std::optional<EventPosition>& position)
{
    return impl_->s.telemetry.death(cause, enemy, position);
}

bool Client::samplePosition(const EventPosition& position)
{
    return impl_->s.telemetry.samplePosition(position);
}

bool Client::error(const std::string& message, const std::string& kind, const std::optional<std::string>& fingerprint, bool handled)
{
    return impl_->s.telemetry.error(message, kind, fingerprint, handled);
}

bool Client::error(const std::exception& err, const std::string& kind, const std::optional<std::string>& fingerprint, bool handled)
{
    return error(std::string(err.what()), kind, fingerprint, handled);
}

void Client::log(const std::string& message)
{
    impl_->s.telemetry.log(message);
}

const std::vector<std::string>& Client::bugCategories()
{
    return detail::BugApi::categories();
}

std::string Client::reportBug(const BugReportInput& input)
{
    return impl_->s.bugApi.report(input);
}

std::vector<BugReportView> Client::myBugReports()
{
    return impl_->s.bugApi.mine();
}

void Client::setBugFixedHandler(std::function<void(const BugReportView&)> handler)
{
    std::function<bool(const BugReportView&)> told;
    if (handler)
        told = [handler = std::move(handler)](const BugReportView& report) {
            handler(report);
            return true;
        };
    setBugFixedReceiver(std::move(told));
}

void Client::setBugFixedReceiver(std::function<bool(const BugReportView&)> receiver)
{
    impl_->s.handlers.bugFixed.set(std::move(receiver));
}

std::optional<std::string> Client::reportCrash(const CrashInput& input)
{
    return impl_->s.crashApi.report(input);
}

std::optional<std::string> Client::reportCrash(const std::string& type, const std::string& message, const std::vector<CrashFrame>& frames, bool handled, const std::optional<std::string>& level,
                                               const std::optional<EventPosition>& position)
{
    CrashInput input;
    input.type = type;
    input.message = message;
    input.frames = frames;
    input.handled = handled;
    input.level = level;
    input.position = position;
    return reportCrash(input);
}

std::vector<CrashIssueView> Client::myCrashes()
{
    return impl_->s.crashApi.mine();
}

void Client::setCrashFixedHandler(std::function<void(const CrashIssueView&)> handler)
{
    std::function<bool(const CrashIssueView&)> told;
    if (handler)
        told = [handler = std::move(handler)](const CrashIssueView& issue) {
            handler(issue);
            return true;
        };
    setCrashFixedReceiver(std::move(told));
}

void Client::setCrashFixedReceiver(std::function<bool(const CrashIssueView&)> receiver)
{
    impl_->s.handlers.crashFixed.set(std::move(receiver));
}

void Client::setCrashedLateHandler(std::function<void(const CrashedLastTime&)> handler)
{
    impl_->s.handlers.crashedLate.set(std::move(handler));
}

std::optional<CrashedLastTime> Client::crashedLastTime() const
{
    return impl_->s.crashApi.crashedLastTime();
}

CrashSetup Client::crashSetup() const
{
    return impl_->s.crashApi.setup();
}

CrashContext Client::crashContext() const
{
    return impl_->s.crashApi.context();
}

void Client::noteCrashMemory(const CrashMemory& memory)
{
    impl_->s.crashApi.noteMemory(memory);
}

void Client::addCrashFrame(const std::string& image)
{
    impl_->s.crashApi.addFrame(image);
}

bool Client::getTelemetryOptOut()
{
    return impl_->s.consent.get();
}

void Client::setTelemetryOptOut(bool optOut)
{
    impl_->s.consent.set(optOut);
}
}  // namespace krtu
