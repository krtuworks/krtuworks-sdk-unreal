#include "ClientServices.h"

#include <stdexcept>

namespace krtu::detail
{
namespace
{
KeyValueStore& servicesSecrets(const Options& o)
{
    if (!o.secrets) throw std::invalid_argument("secrets is the platform's secret store (tokens and the device key)");
    return *o.secrets;
}

HttpTransport& servicesHttp(const Options& o)
{
    if (!o.http) throw std::invalid_argument("http is the engine's HTTP transport");
    return *o.http;
}

/// The platform gives a ticket that proves who is playing and its module is here to give it.
bool servicesTicketOn(const Resolved& options, PlatformServices* services)
{
    return options.traits().ticket.has_value() && services != nullptr;
}

std::function<std::optional<std::string>()> servicesTicketSource(const Resolved& options, PlatformServices* services)
{
    if (!servicesTicketOn(options, services)) return nullptr;
    return [services] { return services->webApiTicket(); };
}

std::function<void(const std::string&)> servicesTicketCancel(const Resolved& options, PlatformServices* services)
{
    if (!servicesTicketOn(options, services)) return nullptr;
    return [services](const std::string& ticket) { services->cancelWebApiTicket(ticket); };
}

/// The game identity's proof for the session open, wrapped under the member that names its service; only a game with an identity bridge has one.
std::function<std::optional<Json>()> servicesIdentityProof(const Resolved& options, const std::shared_ptr<IPlatformIdentityBridge>& bridge, const CancelToken& stop)
{
    if (!options.game() || !bridge) return nullptr;
    return [bridge, stop]() -> std::optional<Json> {
        const auto proof = bridge->getProof(stop);
        if (!proof) return std::nullopt;
        return proof->forSession();
    };
}
}  // namespace

ClientServices::ClientServices(Options o)
    : options(Resolved::from(o)),
      store(erased.guard(o.store ? o.store : std::make_shared<MemoryStore>(), options.clientId)),
      secrets(o.secrets),
      http(o.http),
      platform(o.platformServices),
      gamePlatform(options.game() ? platform.get() : nullptr),
      identity(options, *store, servicesSecrets(o), servicesHttp(o), clock, gamePlatform),
      context(identity, clock),
      handlers(clock),
      api(options, identity, *http, clock),
      events(options, *store, clock, api, [this] { return context.subject(); }),
      progress(options, *store, api, [this] { return context.subject(); }),
      sessions(options, api, [this] { return context.subject(); }, servicesTicketSource(options, gamePlatform), servicesTicketCancel(options, gamePlatform),
               servicesIdentityProof(options, o.identityBridge, identityStop)),
      config(options, api, *store),
      files(
          options, api, *store, [this] { return context.subject(); }, [this] { return identity.generation(); }, [this](const std::string& owner) { return erased.has(owner); },
          [this] { quietly([this] { reminders.remind("first_save"); }); }),
      levels(
          *store, options.clientId, [this] { return context.subject().value_or(anonOwner); }, [this] { return sessions.activeSeconds(); },
          [this](const Json& data) { telemetry.track("progression", data, std::nullopt, std::nullopt); }),
      bugs(
          options, *store, api, [this] { return context.subject().value_or(anonOwner); }, [this] { return context.subject(); },
          [this](const std::string& who, const BugReportView& report) { return handlers.tellBugFixed(who, report); }),
      crashes(
          options, *store, api, [this] { return context.subject().value_or(anonOwner); }, [this] { return context.subject(); },
          [this] { return openSessionId(); }, [this] { return clientConfig.crashesAllowed(); }, [this] { return telemetry.statisticsOn(); }, [this] { return config.crashSettings(); }, [this] { return telemetry.levelLabel(); },
          [this](const std::string& who, const CrashIssueView& issue) { return handlers.tellCrashFixed(who, issue); },
          [this](const CrashedLastTime& crash) { handlers.tellCrashedLate(crash); }),
      presence(
          options, api, *store, gamePlatform != nullptr ? gamePlatform->presence() : nullptr, [this] { return context.subject(); }, [this] { return config.moduleOn("presence"); },
          [this] { return levelInPlay(); }, [this] { return sessions.sessionActiveSeconds(); }, [this](const std::string& line) { bugs.log(line); }),
      positions(options.positionSampleSeconds),
      licences(options, api, *store, gamePlatform != nullptr ? gamePlatform->ownership() : nullptr, [this] { return context.subject(); }),
      economy(
          options, api, *store, identity, [this](bool open) { return sessionIdFor(open); }, [this](const std::string& module) { return config.moduleOn(module); },
          gamePlatform != nullptr ? gamePlatform->purchases() : nullptr, economyStop),
      mobileStore(
          options, api, *store, identity, [this](bool open) { return sessionIdFor(open); }, [this](const std::string& module) { return config.moduleOn(module); }, o.storeBridge,
          [this] { economy.inventory(); }, economyStop),
      mobileAds(options, api, *store, identity, [this](bool open) { return sessionIdFor(open); }, [this] { return config.moduleOn("ads"); }, o.adsBridges),
      announcements(options, api, *store, clock, announcementDeps()),
      consent(options, *store, api, [this] { return context.subject(); }, [this] { return identity.player().has_value(); }),
      clientConfig(
          options, config, identity, sessions, [this](bool on) { announcements.configRead(on); }, [this] { return loop.stopping(); }),
      experiments(api, config, [this] { return context.subject(); }),
      telemetry(options, events, bugs, crashes, sessions, config, levels, positions, presence, consent),
      reminders(options, *store, identity, config, sessions, handlers),
      flusher(
          [this] { return context.uptimeMs(); }, progress, crashes, bugs, events, announcements, config, [this](const std::map<std::string, double>& values) { mirror.mirrorStats(values); },
          [this](const std::string& reason) { reminders.remind(reason); }),
      account(options, *store, sessions),
      progressApi(options, api, progress, account, gamePlatform, [this] { flusher.scheduleSoon(); }, [this](const std::string& reason) { reminders.remind(reason); }),
      leaderboards(options, api, progress),
      mirror(options, api, *store, sessions, config, gamePlatform, makeStatMirror(), makeCloudMirror(), account, progress, progressApi, leaderboards, handlers,
             [this] { return context.subject(); }, [this] { flusher.scheduleSoon(); }),
      platformLinks(api, sessions),
      fileSaves(files, mirror, settler),
      bugApi(config, bugs, [this] { return telemetry.levelLabel(); }, [this] { flusher.scheduleSoon(); }),
      crashApi(crashes, clientConfig, config, sessions, identity, context, [this] { return telemetry.statisticsOn(); }, [this] { return telemetry.levelLabel(); }, [this] { flusher.scheduleSoon(); }),
      guest(options, identity, *http, clock, sessions, [this] { flusher.flush(); }),
      profile(options, api),
      purchases(economy, mobileStore),
      signIns(identity, events, o.identityBridge, servicesTicketOn(options, gamePlatform), identityStop),
      studioTokens(options, api, identity, *http, clock),
      studioCalls(api, identity, studioTokens, *http),
      studioKey(options, servicesSecrets(o)),
      studioLicence(options, gamePlatform, api, options.game() ? o.deviceProofBridge : nullptr),
      sharedRecords(*store, options.clientId),
      owners{&events, &progress, &bugs, &crashes, &files, &announcements, &economy, &mobileStore, &sharedRecords, &licences, &presence, &levels, &consent, &mirror},
      erasure(*store, options.clientId, servicesSecrets(o).processScope(), [this](const std::string& subject) { return erased.fence(subject); }, owners, [this] { return identity.player() ? std::optional<std::string>(identity.player()->subject) : std::nullopt; },
                [this](const std::string& subject, bool lockHeld) { return identity.release(subject, lockHeld); }),
      arrival(Arrival::Parts{options, identity, api, config, clientConfig, sessions, bugs, crashes, files, announcements, consent, licences, presence, economy, mobileStore, mirror,
                             flusher, handlers, signIns, economyWorker, owners, gamePlatform, [this] { return loop.stopping(); }}),
      lifecycle(PlayerLifecycle::Parts{identity, sessions, mobileAds, presence, announcements, events, progress, bugs, crashes, licences, positions, consent, experiments, mirror, studioTokens, handlers,
                                       arrival, settler, owners, erasure, [this] { erased.sweep(); }, [this] { return loop.stopping(); }, [this] { return clientConfig.sessionsWanted(); }, [this] { flusher.flush(); }}),
      clientTick(ClientTick::Parts{context, sessions, presence, crashes, events, mirror, clientConfig, files, announcements, flusher}),
      loop([this] { clientTick.tick(); }),
      backgroundLoop(o.backgroundLoop)
{
    sessions.setEntitlementsHandler([this](const Json& items) { licences.fromSession(items); });
    // Learned on the thread of a write that may hold a queue's lock: the account's end is told from the settler, never from there.
    erased.onLearned([this](const std::string& subject) {
        settler.post([this, subject] {
            try
            {
                identity.markDeleted(subject);
            }
            catch (...)
            {
                // markDeleted ends in the account_deleted refusal it was made for; the erasure it started is what counts.
            }
        });
    });
}

std::unique_ptr<StatMirror> ClientServices::makeStatMirror()
{
    PlatformStats* stats = gamePlatform != nullptr ? gamePlatform->stats() : nullptr;
    if (stats == nullptr) return nullptr;
    return std::make_unique<StatMirror>(*stats, [this] { return context.uptimeMs(); });
}

std::unique_ptr<CloudMirror> ClientServices::makeCloudMirror()
{
    PlatformCloud* cloud = gamePlatform != nullptr ? gamePlatform->cloud() : nullptr;
    if (cloud == nullptr) return nullptr;
    return std::make_unique<CloudMirror>(
        *cloud, files, *store, options.clientId, [this](const std::string& owner, const PlatformSaveConflict& conflict) { handlers.tellPlatformSaveConflict(owner, conflict); },
        [this](const std::string& code, const std::string& slot) { telemetry.error(options.platform + " cloud: " + code + " (" + slot + ")", "other", "sdk." + code, true); });
}

Announcements::Deps ClientServices::announcementDeps()
{
    Announcements::Deps deps;
    deps.subject = [this] { return context.subject(); };
    deps.session = [this]() -> std::optional<std::string> { return clientConfig.sessionsWanted() ? sessions.reference() : std::nullopt; };
    deps.gateClosed = [this] { return clientConfig.gateClosed(); };
    deps.moduleInConfig = [this] { return config.moduleOn("announcements"); };
    deps.consent = [this] { return consent.forAnnouncements(); };
    deps.sendSoon = [this] { flusher.scheduleSoon(); };
    deps.log = [this](const std::string& line) { bugs.log(line); };
    return deps;
}

std::optional<std::string> ClientServices::openSessionId()
{
    const auto session = sessions.session();
    return session ? std::optional<std::string>(session->id) : std::nullopt;
}

std::optional<std::string> ClientServices::sessionIdFor(bool open)
{
    if (open && !sessions.session() && clientConfig.sessionsWanted()) quietly([this] { sessions.open(); });
    return openSessionId();
}

std::optional<std::string> ClientServices::levelInPlay()
{
    const auto place = levels.inPlay();
    return place ? std::optional<std::string>(place->level) : std::nullopt;
}

void ClientServices::start()
{
    lifecycle.begin(identity.load());
    config.load();
    crashes.start();
    economy.setChangedHandler([this](const std::string& owner, const EconomyInventory& inventory) {
        const auto handler = handlers.economyChanged.get();
        if (handler) handlers.tellAbout(owner, [&handler, &inventory] { handler(inventory); });
        quietly([this] { mobileAds.refreshBanners(); });
    });
    identity.addListener([this](const IdentityChange& change) { lifecycle.onIdentityChanged(change); });
    identity.setDeletedHandler([this](const std::string& owner) { lifecycle.dropOwner(owner); });
    flusher.begin();
    clientTick.begin();
    settler.post([this, startedAt = identity.generation()] { arrival.settle(startedAt); });
    if (backgroundLoop) loop.start();
}

void ClientServices::ready()
{
    // What the waited work starts is waited for too: a sign-in inside the launch's settle tells a notice whose listener posts the arrival, maybe after
    // the wait's own marks were taken. A round repeats until one ends with nothing told or posted since it began. A listener or the settler itself
    // does not wait for itself (waitHeard and drain return at once there), so it leaves after the first round nothing new happens in.
    for (;;)
    {
        const auto told = identity.toldSoFar();
        const auto posted = settler.postedSoFar();
        identity.waitHeard();
        settler.drain();
        if (identity.toldSoFar() == told && settler.postedSoFar() == posted) return;
    }
}

void ClientServices::shutdown()
{
    if (!loop.stop()) return;
    // A wait for the game identity's first answer ends first: the settler thread may be in it.
    identityStop.cancel();
    // What waits in memory reaches the store first: the loop thread may be inside a long call, and the caller may not wait for it.
    quietly([this] { events.persist(); });
    loop.join();
    levels.finish("quit", std::nullopt);
    quietly([this] { events.persist(); });
    quietly([this] { files.sendScheduled(true); });
    mirror.storeStats(true);
    sessions.end();
    crashes.end();
    settler.stop();
    economyStop.cancel();
    economyWorker.stop();
    announcements.stop();
}
}  // namespace krtu::detail
