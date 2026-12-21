// The client's calls about the player's own records: progress, leaderboards, the platform account, presence, licences,
// the profile, a guest's own account and the saves. Each forwards to a part (see Client.cpp).
#include "ClientImpl.h"

namespace krtu
{
void Client::incrementStat(const std::string& key, double by)
{
    impl_->s.progressApi.increment(key, by);
}

void Client::setStat(const std::string& key, double value)
{
    impl_->s.progressApi.set(key, value);
}

void Client::submitScore(const std::string& key, std::int64_t value, const std::optional<std::string>& details)
{
    impl_->s.progressApi.submitScore(key, value, details);
}

void Client::unlockAchievement(const std::string& key)
{
    impl_->s.progressApi.unlock(key);
}

ProgressView Client::getProgress()
{
    return impl_->s.progressApi.read();
}

std::vector<ProgressRefusal> Client::progressRefusals() const
{
    return impl_->s.progress.refusals();
}

std::vector<LeaderboardView> Client::getLeaderboards(const std::optional<std::string>& locale)
{
    return impl_->s.leaderboards.boards(locale);
}

LeaderboardPage Client::getLeaderboardEntries(const std::string& key, const std::string& scope, int limit, int offset, const std::optional<std::string>& period)
{
    return impl_->s.leaderboards.entries(key, scope, limit, offset, period);
}

LeaderboardPeriods Client::getLeaderboardPeriods(const std::string& key, int limit, int offset)
{
    return impl_->s.leaderboards.periods(key, limit, offset);
}

PlatformSyncResult Client::syncPlatformAchievements()
{
    return impl_->s.mirror.syncAchievements();
}

std::optional<PlatformLink> Client::platformLink() const
{
    return impl_->s.platformLinks.current();
}

std::vector<PlatformLink> Client::platformLinks()
{
    return impl_->s.platformLinks.list();
}

PlatformLink Client::answerPlatformLinkConsent(const std::string& platform, const std::string& platformAccountId, bool allow)
{
    return impl_->s.platformLinks.answerConsent(platform, platformAccountId, allow);
}

bool Client::removePlatformLink(const std::string& platform, const std::string& platformAccountId)
{
    return impl_->s.platformLinks.remove(platform, platformAccountId);
}

PlatformLink Client::answerPlatformConsent(bool allow)
{
    return impl_->s.mirror.answerConsent(allow);
}

void Client::setPlatformLinkNoticeHandler(std::function<void(const PlatformLink&)> handler)
{
    impl_->s.handlers.platformLinkNotice.set(std::move(handler));
}

void Client::setPlatformSaveConflictHandler(std::function<void(const PlatformSaveConflict&)> handler)
{
    impl_->s.handlers.platformSaveConflict.set(std::move(handler));
}

void Client::syncPlatformFiles()
{
    impl_->s.mirror.mirrorFiles(std::nullopt);
}

PresenceResult Client::setPresence(const std::string& key, const std::map<std::string, std::string>& params)
{
    return impl_->s.presence.set(key, params);
}

void Client::clearPresence()
{
    impl_->s.presence.clear();
}

void Client::setPresenceGroup(const std::optional<std::string>& groupId, const std::optional<int>& size)
{
    impl_->s.presence.setGroup(groupId, size);
}

std::optional<bool> Client::presenceVisible()
{
    return impl_->s.presence.visible();
}

void Client::setPresenceVisible(bool visible)
{
    impl_->s.presence.setVisible(visible);
}

std::vector<Entitlement> Client::entitlements()
{
    return impl_->s.options.game() ? impl_->s.licences.list() : std::vector<Entitlement>{};
}

std::vector<Entitlement> Client::refreshEntitlements()
{
    return impl_->s.options.game() ? impl_->s.licences.refresh() : std::vector<Entitlement>{};
}

bool Client::ownsDlc(const std::string& key)
{
    return impl_->s.options.game() && impl_->s.licences.ownsDlc(key);
}

const std::vector<std::string>& Client::avatarReportReasons()
{
    return detail::ProfileApi::avatarReportReasons();
}

bool Client::reportAvatar(const std::string& subject, const std::string& reason, const std::string& note)
{
    return impl_->s.profile.reportAvatar(subject, reason, note);
}

Json Client::getStatus()
{
    return impl_->s.profile.status();
}

PlayerProfile Client::getProfile()
{
    return impl_->s.profile.profile();
}

PlayerProfile Client::updateProfile(const Json& fields)
{
    return impl_->s.profile.update(fields);
}

std::string Client::requestGuestDeletion()
{
    return impl_->s.guest.requestDeletion();
}

std::string Client::cancelGuestDeletion()
{
    return impl_->s.guest.cancelDeletion();
}

Json Client::guestDataExport(bool request)
{
    return impl_->s.guest.dataExport(request);
}

SlotList Client::listFiles()
{
    return impl_->s.files.list();
}

std::optional<FileRead> Client::readFile(const std::string& slot, const std::optional<SaveDevice>& device, const std::optional<std::string>& ifNoneMatch)
{
    return impl_->s.files.read(slot, device, ifNoneMatch);
}

FileVersion Client::saveFile(const std::string& slot, const std::string& data, const std::optional<std::string>& baseVersion)
{
    return impl_->s.fileSaves.save(slot, data, baseVersion);
}

FileVersion Client::saveSettings(const std::string& slot, const std::string& data, const std::optional<SaveDevice>& device)
{
    return impl_->s.fileSaves.saveSettings(slot, data, device);
}

std::vector<WaitingSave> Client::waitingSaves(const std::string& owner)
{
    return impl_->s.files.waitingFor(owner);
}

FileVersion Client::adoptWaitingSave(const std::string& uploadId, const std::optional<std::string>& baseVersion)
{
    return impl_->s.files.adoptWaiting(uploadId, baseVersion);
}

void Client::discardWaitingSave(const std::string& uploadId)
{
    impl_->s.files.discardWaiting(uploadId);
}

FileVersion Client::resolveFile(const std::string& slot, const std::string& keep, const std::string& current)
{
    return impl_->s.fileSaves.resolve(slot, keep, current);
}

std::vector<ResumedUpload> Client::resumeFiles()
{
    return impl_->s.files.resume();
}
}  // namespace krtu
