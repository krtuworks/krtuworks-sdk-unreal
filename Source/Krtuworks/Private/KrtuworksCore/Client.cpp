// The client's own life and who plays. Its other calls are in the ClientCalls*.cpp files, one subject each: Client.h
// is the app's API and stays one class, so its calls are defined in several files, each only forwarding to a part
// (the parts are in ClientServices.h).
#include "ClientImpl.h"

namespace krtu
{
Client::Client(Options options) : impl_(std::make_unique<Impl>(std::move(options)))
{
}

Client::~Client()
{
    if (impl_) impl_->s.shutdown();
}

std::unique_ptr<Client> Client::initialize(Options options)
{
    std::unique_ptr<Client> client(new Client(std::move(options)));
    client->impl_->s.start();
    return client;
}

std::optional<Player> Client::player() const
{
    return impl_->s.identity.player();
}

CallMoment Client::callMoment() const
{
    return impl_->s.context.moment();
}

void Client::atMoment(const CallMoment& moment, const std::function<void()>& call)
{
    const detail::MomentScope scope(moment);
    call();
}

PlayerTurn Client::playerTurn() const
{
    return impl_->s.identity.turn();
}

const std::string& Client::environment() const
{
    return impl_->s.options.environment;
}

const std::string& Client::appType() const
{
    return impl_->s.options.type;
}

void Client::setIdentityChangedHandler(std::function<void(const IdentityChange&)> handler)
{
    impl_->s.handlers.identityChanged.set(std::move(handler));
}

void Client::setPlayerChangingHandler(std::function<void(const PlayerTurn&)> handler)
{
    impl_->s.identity.setChanging(std::move(handler));
}

void Client::setMergeSettledHandler(std::function<void(const MergeSettlement&)> handler)
{
    impl_->s.handlers.mergeSettled.set(std::move(handler));
}

void Client::setLinkReminderHandler(std::function<void(const std::string& reason)> handler)
{
    impl_->s.handlers.linkReminder.set(std::move(handler));
}

Player Client::signInAsGuest(const std::optional<std::string>& birthDate, const std::optional<std::string>& acceptedTerms)
{
    return impl_->s.signIns.guest(birthDate, acceptedTerms);
}

void Client::startNewGuest(const std::optional<std::string>& refusedKey, const std::optional<std::int64_t>& refusedAttempt)
{
    impl_->s.identity.startNewGuest(refusedKey, refusedAttempt);
}

Player Client::signInWithBrowser(const std::function<void(const std::string& url)>& openBrowser, const CancelToken& cancel, bool carryGuest)
{
    return impl_->s.signIns.browser(openBrowser, cancel, carryGuest);
}

std::string Client::appScheme() const
{
    return impl_->s.identity.appScheme();
}

Player Client::signInWithApp(const std::function<std::string(const std::string& url, const std::string& scheme, const CancelToken& cancel)>& authenticate, const CancelToken& cancel,
                             bool carryGuest)
{
    return impl_->s.signIns.app(authenticate, cancel, carryGuest);
}

Player Client::completeSignIn(const std::string& callbackUrl)
{
    return impl_->s.identity.completeSignIn(callbackUrl);
}

DeviceLink Client::startDeviceLink(const std::optional<std::string>& deviceName)
{
    return impl_->s.identity.startDeviceLink(deviceName);
}

Player Client::finishDeviceLink(const DeviceLink& link, const CancelToken& cancel)
{
    return impl_->s.identity.finishDeviceLink(link, cancel);
}

void Client::signOut()
{
    impl_->s.lifecycle.signOut();
}

Player Client::signInWithPlatform()
{
    return impl_->s.signIns.platform();
}

void Client::ready()
{
    impl_->s.ready();
}

void Client::waitPurchaseRecovery()
{
    ready();
    impl_->s.economyWorker.drain();
}

void Client::setForeground(bool foreground)
{
    auto& s = impl_->s;
    s.sessions.setForeground(foreground);
    s.crashes.setForeground(foreground);
    if (foreground)
    {
        s.announcements.foreground();
        if (s.announcements.due()) s.settler.post([&s] { detail::quietly([&s] { s.flusher.flush(); }); });
        return;
    }
    detail::quietly([&s] { s.events.persist(); });
    s.mirror.storeStats(true);
    // The app may not come back: a settings save that waits for its turn goes now.
    s.settler.post([&s] { detail::quietly([&s] { s.mirror.sentSettings(s.files.sendScheduled(true)); }); });
}

void Client::online()
{
    auto& s = impl_->s;
    s.events.resetBackoff();
    s.progress.resetBackoff();
    s.bugs.resetBackoff();
    s.crashes.resetBackoff();
    s.sessions.resetOpenBackoff();
    s.settler.post([&s] {
        detail::quietly([&s] { s.mirror.sentSettings(s.files.sendScheduled(true)); });
        s.flusher.flush();
    });
}

std::optional<std::int64_t> Client::serverOffsetMs() const
{
    return impl_->s.clock.serverOffsetMs();
}

void Client::tick()
{
    impl_->s.clientTick.tick();
}

void Client::shutdown()
{
    impl_->s.shutdown();
}

void Client::closeNetwork()
{
    if (impl_->s.http) impl_->s.http->close();
}

SendResult Client::flush()
{
    return impl_->s.flusher.flush();
}

void Client::sessionRound()
{
    impl_->s.sessions.round();
}

WaitingCounts Client::waiting()
{
    auto& s = impl_->s;
    const auto owner = s.context.subject().value_or(detail::anonOwner);
    return WaitingCounts{s.events.size(owner), s.progress.waiting(owner), s.bugs.waiting(), s.crashes.waiting(), s.announcements.waiting()};
}

void Client::refreshConfig()
{
    impl_->s.clientConfig.refresh();
}

Gate Client::getGate() const
{
    return impl_->s.clientConfig.gate();
}

std::map<std::string, bool> Client::moduleStates() const
{
    return impl_->s.clientConfig.moduleStates();
}

std::vector<Experiment> Client::refreshExperiments()
{
    return impl_->s.experiments.refresh();
}

Json Client::value(const std::string& key) const
{
    return impl_->s.experiments.value(key);
}
}  // namespace krtu
