#include "KrtuworksCore/Ui.h"

#include <stdexcept>

#include "Infrastructure.h"
#include "UiAge.h"
#include "UiAnnouncementShows.h"
#include "UiContext.h"
#include "UiCrashQuestion.h"
#include "UiPlayers.h"
#include "UiReminder.h"
#include "UiSaves.h"
#include "UiSignIn.h"

namespace krtu
{
/// The screen flows, each owning its own state; every controller call forwards to one of them.
struct UiController::Flows
{
    Flows(Client& client, UiHost& host, const UiOptions& options)
        : context(client, host, options), signIn(context), age(context, signIn), players(context, signIn, age), saves(context), reminder(context, signIn), crash(context), announcements(context)
    {
    }

    detail::UiContext context;
    detail::UiSignIn signIn;
    detail::UiAge age;
    detail::UiPlayers players;
    detail::UiSaves saves;
    detail::UiReminder reminder;
    detail::UiCrashQuestion crash;
    detail::UiAnnouncementShows announcements;
};

UiController::UiController(std::shared_ptr<Client> client, std::shared_ptr<UiHost> host, UiOptions options)
    : client_(std::move(client)), host_(std::move(host)), options_(std::move(options))
{
    if (!client_ || !host_) throw std::invalid_argument("the ready-made screens need a client and a host");
    if (options_.signInMode == UiSignInMode::Browser && !options_.openUrl) throw std::invalid_argument("the browser sign-in needs UiOptions::openUrl");
    if (options_.signInMode == UiSignInMode::App && !options_.authenticate) throw std::invalid_argument("the phone sign-in needs UiOptions::authenticate");
    if (!options_.memory) options_.memory = std::make_shared<MemoryStore>();
    if (!options_.now) options_.now = [] { return detail::nowMs(); };
    if (!options_.utcOffsetMinutes) options_.utcOffsetMinutes = systemUtcOffsetMinutes;
    flows_ = std::make_shared<Flows>(*client_, *host_, options_);
}

std::string UiController::t(const std::string& key, const std::map<std::string, std::string>& vars) const
{
    return flows_->context.t(key, vars);
}

std::string UiController::platformName(const std::string& platform) const
{
    return flows_->context.platformName(platform);
}

bool UiController::signInOffered() const
{
    return flows_->signIn.offered();
}

UiResult UiController::ensurePlayer()
{
    return flows_->players.ensurePlayer();
}

UiResult UiController::signIn(const CancelToken& cancel)
{
    return flows_->signIn.signIn(cancel);
}

void UiController::signOut()
{
    client_->signOut();
}

SaveChoice UiController::save(const std::string& slot, const std::string& bytes, const std::optional<std::string>& base, const std::string& name)
{
    return flows_->saves.save(slot, bytes, base, name);
}

SaveChoice UiController::chooseSave(const std::string& slot, const std::string& bytes, const FileVersion& current, const std::string& name)
{
    return flows_->saves.chooseSave(slot, bytes, current, name);
}

std::vector<ResolvedSave> UiController::resolveMergedSaves()
{
    return flows_->saves.resolveMergedSaves();
}

void UiController::resolvePlatformSaveConflict(const PlatformSaveConflict& conflict)
{
    flows_->saves.resolvePlatformSaveConflict(conflict);
}

void UiController::remind()
{
    flows_->reminder.remind();
}

UiCrashOutcome UiController::askAfterCrash()
{
    return flows_->crash.ask();
}

std::optional<AnnouncementAction> UiController::showAnnouncements()
{
    return flows_->announcements.window();
}

std::optional<AnnouncementAction> UiController::showAnnouncementInbox()
{
    return flows_->announcements.inbox();
}
}  // namespace krtu
