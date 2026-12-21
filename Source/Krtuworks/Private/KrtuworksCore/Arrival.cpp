#include "Arrival.h"

namespace krtu::detail
{
Arrival::Arrival(const Parts& parts) : p_(parts)
{
}

void Arrival::settle(std::optional<int> startedAt)
{
    if (p_.stopping()) return;
    // The player first, then the generation: a player who arrives between the two reads moves the generation, so this settle leaves the arrival to the sign-in's own.
    const auto current = p_.identity.player();
    if (startedAt && p_.identity.generation() != *startedAt) return;
    if (!current)
    {
        // A game that needs the server on its very first launch asks it now, and says so when it cannot.
        p_.clientConfig.askOnFirstLaunch();
        if (signInWithPlatformOnce()) return;
        if (p_.identity.meta().guestRequest) quietly([this] { p_.signIns.guest(std::nullopt, std::nullopt); });
        return;
    }
    // The launch's announcement read goes beside the rest of the start (on the announcements' worker): nothing waits for it.
    quietly([this, &current] { p_.announcements.arrive(current->subject); });
    for (auto* owner : p_.owners) owner->adoptAnonymous(current->subject);
    quietly([this, &current] { settleMerges(current->subject); });
    quietly([this] { p_.consent.read(); });
    quietly([this] { p_.licences.ensureLoaded(); });
    if (p_.stopping()) return;
    if (p_.options.sessions && p_.config.moduleOn("sessions")) quietly([this] { p_.sessions.open(); });
    if (p_.options.game() && p_.options.traits().licences) quietly([this] { p_.licences.refresh(); });
    if (p_.options.game() && p_.options.traits().sale == PlatformSale::Overlay) p_.economyWorker.post([this] { p_.economy.recover(); });
    if (p_.mobileStore.active()) p_.economyWorker.post([this] { p_.mobileStore.recover(); });
    quietly([this] { p_.presence.refresh(); });
    quietly([this] { p_.files.resume(); });
    quietly([this] { p_.flusher.flush(); });
    if (p_.config.moduleOn("bugReports")) quietly([this] { p_.bugs.checkFixed(); });
    if (p_.config.moduleOn("crashReports")) quietly([this] { p_.crashes.checkFixed(); });
    if (p_.platform != nullptr) quietly([this] { p_.mirror.settleLink(); });
}

bool Arrival::signInWithPlatformOnce()
{
    if (!p_.options.autoPlatformSignIn || !p_.signIns.hasBridge() || platformTried_.load() || p_.identity.meta().signedOutByPlayer) return false;
    // Once per launch: any answer but a linked account leaves the launch as it was.
    platformTried_.store(true);
    quietly([this] { p_.signIns.platform(); });
    return p_.identity.player().has_value();
}

void Arrival::settleMerges(const std::string& current)
{
    for (const auto& previous : p_.identity.waitingOwners())
    {
        if (previous == current || !isPairwiseSubject(previous))
        {
            // The same player again (a guest who plays once more) keeps its key: nothing was merged.
            p_.identity.forgetWaitingOwner(previous);
            continue;
        }
        PlayerCall call;
        call.method = "POST";
        call.json = Json::object({{"previousSubject", previous}});
        const auto answer = p_.api.player("/v1/me/merge-check", call);
        if (answer.body().getBool("confirmed") != std::optional<bool>(true)) continue;
        for (auto* owner : p_.owners) owner->merged(previous, current);
        p_.identity.forgetWaitingOwner(previous, true);
        MergeSettlement settled{previous, p_.files.waitingFor(previous)};
        const auto handler = p_.handlers.mergeSettled.get();
        if (handler) quietly([&handler, &settled] { handler(settled); });
    }
}
}  // namespace krtu::detail
