#pragma once

#include <functional>
#include <mutex>
#include <optional>
#include <string>
#include <vector>

#include "Announcements.h"
#include "Arrival.h"
#include "Bugs.h"
#include "ClientHandlers.h"
#include "Crashes.h"
#include "Entitlements.h"
#include "Events.h"
#include "Experiments.h"
#include "MobileAds.h"
#include "OwnerData.h"
#include "OwnerErasure.h"
#include "PlatformMirror.h"
#include "Positions.h"
#include "Presence.h"
#include "Progress.h"
#include "StatsConsent.h"
#include "StudioServerTokens.h"

namespace krtu::detail
{
/// What the client does when the player changes: the session ends, the ads and the announcements drop the last
/// player's, what the last player's answers left in memory is forgotten, the queues try again, and the arrival of the new
/// player is posted to the settler. And the sign-out around the identity's two halves, and the drop of an account that is gone.
///
/// `ownerMutex_` guards `owner_`, the player the session belongs to, and is held across the part calls of a change of
/// owner (so two changes are told one at a time). Order: `ownerMutex_`, then the parts' own mutexes (the session
/// keeper's, the ads', the announcements', the consent's, the experiments', the identity state's, each a leaf of its own).
/// Nothing a part calls out to the app runs under it except through the parts' own rules.
class PlayerLifecycle
{
public:
    struct Parts
    {
        Identity& identity;
        SessionKeeper& sessions;
        MobileAds& mobileAds;
        Presence& presence;
        Announcements& announcements;
        EventQueue& events;
        ProgressQueue& progress;
        BugReports& bugs;
        CrashReports& crashes;
        Entitlements& licences;
        PositionSampler& positions;
        StatsConsent& consent;
        Experiments& experiments;
        PlatformMirror& mirror;
        StudioServerTokens& studioTokens;
        ClientHandlers& handlers;
        Arrival& arrival;
        Worker& settler;
        /// Every part that keeps data for a player.
        const std::vector<OwnerData*>& owners;
        /// Erases what a deleted account left, across launches.
        OwnerErasure& erasure;
        /// Deletes what another client of this device left for an owner that was erased (`ErasedOwners::sweep`).
        std::function<void()> sweepErased;
        std::function<bool()> stopping;
        std::function<bool()> sessionsWanted;
        std::function<void()> flush;
    };

    explicit PlayerLifecycle(const Parts& parts);

    /// The player who plays when the client starts owns the session.
    void begin(const std::optional<Player>& player);
    /// The identity changed: the parts follow, and the app is told.
    void onIdentityChanged(const IdentityChange& change);
    /// An account that is gone: nothing of it is sent again.
    void dropOwner(const std::string& owner);
    /// Signs the player out in the identity's two halves, sending the queue and ending the session between them.
    void signOut();

private:
    void forgetPlayer();
    void resetBackoffs();

    Parts p_;
    std::mutex ownerMutex_;
    std::optional<std::string> owner_;
};
}  // namespace krtu::detail
