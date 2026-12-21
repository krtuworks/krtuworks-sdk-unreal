#pragma once

#include <cstdint>
#include <functional>
#include <mutex>
#include <string>

#include "Infrastructure.h"

namespace krtu::detail
{
/// What this device keeps of the announcements: each player's copy (the window's pages, the inbox, the badge, the
/// record of what was offered) and the settings every player shares. The settings it holds are guarded by its own
/// mutex, which is a leaf: nothing is called while it is held.
class AnnouncementsCopies
{
public:
    AnnouncementsCopies(const std::string& clientId, KeyValueStore& store) : clientId_(clientId), store_(store) {}

    /// The store key of `owner`'s copy; the queue's entries and locks are named under it.
    std::string key(const std::string& owner) const;
    Json load(const std::string& owner);
    /// One change of `owner`'s copy at a time, across clients on one store.
    void edit(const std::string& owner, const std::function<void(Json&)>& change);
    /// The next request number of `owner`'s reads on this device: an answer replaces a part of the copy only when its
    /// number is above the one that part last took.
    std::int64_t nextSeq(const std::string& owner);
    /// `from`'s record of what was offered joins `to`'s, and `from`'s copy goes.
    void mergeRecord(const std::string& from, const std::string& to);
    void remove(const std::string& owner);

    void loadShared();
    void takeSettings(const Json& json);
    /// One change of the shared settings at a time: the stored record is read again under the lock and changed there.
    void saveShared(const std::function<void(Json&)>& change);
    AnnouncementSettings settings();
    int refreshSeconds();
    int offlineDays();
    int eventsMax();
    int recentMax();

private:
    std::string sharedKey() const;

    const std::string& clientId_;
    KeyValueStore& store_;
    std::mutex mutex_;
    bool sharedLoaded_ = false;
    int openRefreshSeconds_ = 50;
    int offlineDays_ = 7;
    std::int64_t settingsVersion_ = 0;
    int eventsMax_ = 30;
    int recentMax_ = 1000;
};
}  // namespace krtu::detail
