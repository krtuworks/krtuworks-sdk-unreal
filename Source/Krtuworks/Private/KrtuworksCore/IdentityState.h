#pragma once

#include <atomic>
#include <mutex>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include "ErasureNote.h"
#include "IdentityListeners.h"
#include "IdentityModel.h"
#include "IdentityNotices.h"

namespace krtu::detail
{
/// Who plays here and what is kept of it: the tokens in memory and in the platform's secret store, the device key,
/// the meta record (epoch, waiting owners, the guest's age answers) in the plain store.
///
/// Locks: `stateMutex_` guards `tokens_` and, with it, every bump of `generation_`; it is a leaf (nothing is called out
/// while it is held). Writes of the stored records are not guarded here: they happen under the named lock `lockName()`
/// that the sign-in parts take (the order is: that named lock, then `stateMutex_`). `merging_` is atomic.
class IdentityState
{
public:
    IdentityState(const Resolved& opts, KeyValueStore& store, KeyValueStore& secrets, IdentityListeners& listeners);

    std::string key(const std::string& name) const;
    /// The process-wide lock name every write of the stored tokens and meta happens under (two clients on one store share it).
    std::string lockName() const;
    /// The identity lock: in this process, then in every process that shares the secret store. Every section that reads and then writes who plays goes through here.
    /// What the game is to be told in the section is queued and delivered after the lock is released (`IdentityNotices`).
    IdentitySection lockIdentity();

    /// Reads the stored tokens into memory.
    std::optional<Player> load();
    /// The identity the device keeps of the deleted account `subject` (its tokens and its device key) is gone, or is another player's. False when the store
    /// refuses: the erasure note then stays. Under the identity lock (taken here unless `lockHeld`), so a sign-in meanwhile is never taken for the deleted one.
    bool release(const std::string& subject, bool lockHeld);
    std::optional<Player> player() const;
    PlayerTurn turn() const;
    int generation() const noexcept { return generation_.load(); }
    /// The tokens held in memory, as one copy.
    std::optional<StoredTokens> held() const;
    /// The stored tokens belong to another player than the one held here.
    bool otherThanHeld(const StoredTokens& stored) const;
    /// Tokens another instance wrote for a different player are taken up like a sign-in here: the app and the client are told. Under the identity lock.
    void adoptFromAnotherInstance(const StoredTokens& stored);
    bool holds(const SignOutTicket& ticket) const;
    static Player playerOf(const StoredTokens& tokens);

    /// The tokens as the secret store has them (another instance on the same store may have written them); not those of an account the server said is
    /// deleted whose identity stays stored for want of its erasure note (`noteDeleted`).
    std::optional<StoredTokens> loadTokens();
    /// Holds `next` (or nobody) in memory and in the secret store (a store that refuses keeps it in memory to be written again); a change of player runs the changing handler first
    /// (outside `stateMutex_`) and bumps the generation. `ended`: the session a removal is for; a stored record of another session (written by
    /// another client meanwhile) stays.
    void adopt(const std::optional<StoredTokens>& next, const std::optional<EndedSession>& ended = std::nullopt);

    /// The account of `subject` is deleted: the note that its data is to be erased is written before anything of its identity leaves the device. True
    /// when the note is durable and the identity may go; false when the store refused it: the identity then stays stored, so a later launch is told
    /// `account_deleted` again and erases again.
    bool noteDeleted(const std::string& subject);
    /// `noteDeleted` for a subject whose identity was kept for want of the note; true at once for any other.
    bool noteIfRetained(const std::optional<std::string>& subject);
    /// Ends the session of the signed-in player in memory only: what the store holds of it stays.
    void endInMemory();
    /// True the first time the deleted account behind `id` (the subject) is asked about in this process: the game is told once however often the
    /// cleanup is tried.
    bool firstTellOfDeleted(const std::string& id);

    /// The meta record, with the owners whose merge check the store refused to record (`oweOwner`) among the waiting ones.
    IdentityMeta meta();
    void saveMeta(const IdentityMeta& meta);
    /// The store refused to record that `subject` waits for its merge check: it is read back with the stored ones and written with the next meta save.
    void oweOwner(const std::string& subject);
    std::vector<std::string> waitingOwners();
    /// `subject` no longer waits. With `retiredKey` the merge is settled and the key of that guest (retired by the server) goes too; without it the guest
    /// plays on this device again, or the entry named nobody, and its key is its own.
    void forgetWaitingOwner(const std::string& subject, bool retiredKey = false);
    /// The same, for a caller that holds the state lock: `subject` no longer waits and its guest key goes (an account that is deleted).
    void forgetOwnerLocked(const std::string& subject);
    static void addWaiting(IdentityMeta& meta, const std::string& subject);
    /// After a sign-in: the guest whose proof the sign-in carried (`carried`, the subject of the key that signed it) waits for the merge check of the player
    /// who signed in when that is another player. A guest left behind without being carried is never merged, so it never waits. Only what the sign-in
    /// carried and who it made decide: not the player the store held at that moment, which another process may have changed. Returns the owner that now waits.
    static std::optional<std::string> noteLeftGuest(IdentityMeta& meta, const StoredTokens& next, const std::optional<std::string>& carried);
    /// The meta record of a finished sign-in, written after its tokens were taken up (the code or the proof is spent, the tokens exist nowhere else): the
    /// kept age answers go and the player no longer counts as signed out. A store that refuses leaves the record owed, with the guest `waiting` for the
    /// merge check, written with the next meta save. Under the identity lock; never throws for the store.
    void saveSignInRecord(IdentityMeta meta, const std::optional<std::string>& waiting = std::nullopt);
    /// The sign-ins the player started in this process; a guest made in the background while it moved is not used.
    int intents() const noexcept { return intents_.load(); }
    void startIntent() noexcept { ++intents_; }

    std::optional<DeviceKey> loadDeviceKey();
    void saveDeviceKey(const DeviceKey& deviceKey);
    void removeDeviceKey();

    /// Tells the game of a change, in the order the state changed: after the identity lock when it is called under it.
    void emit(const IdentityChange& change) { notices_.tell(change); }
    /// The deleted-account handler hears `subject`, in the same order and after the same lock.
    void tellDeleted(const std::string& subject) { notices_.tellDeleted(subject); }
    /// Waits until the listeners heard every change told before this call.
    void waitHeard() { notices_.waitHeard(); }
    /// How many changes were told so far.
    std::uint64_t toldSoFar() { return notices_.toldSoFar(); }
    /// The server is merging the player's account: the game is told once per episode.
    void noteMerging(const std::string& subject);
    void noteMergeEnded(const std::string& subject);

private:
    /// Writes the tokens (or their removal) to the secret store; false when the store refused or the stored identity of a deleted account is still needed.
    /// `over` is the stored record the write replaces (what the store held, else `prior`). A removal for `ended` leaves a stored record of another session.
    bool persist(const std::optional<StoredTokens>& next, const std::optional<EndedSession>& ended, const std::optional<StoredTokens>& prior,
                 std::optional<StoredTokens>& over);
    /// The same stored record, down to the tokens: a newer generation of one player is another record.
    static bool sameRecord(const std::optional<StoredTokens>& a, const std::optional<StoredTokens>& b);
    /// The stored record belongs to the session that ended (same subject, and same sign-in when the ended one is named).
    static bool endsSession(const StoredTokens& stored, const EndedSession& ended);
    /// Keeps `subject`'s stored identity from being read back as the player in this process.
    void withhold(const std::string& subject);
    /// What the erasure note says of `subject`: named, not named, or unknown because the note cannot be read.
    enum class NoteSays { Named, NotNamed, Unreadable };
    NoteSays noteSays(const std::string& subject);

    const Resolved& opts_;
    KeyValueStore& store_;
    KeyValueStore& secrets_;
    IdentityListeners& listeners_;
    IdentityNotices notices_;
    ErasureNote note_;
    /// Accounts the server said are deleted whose identity stays stored because their note could not be written: not signed in again in this launch.
    std::set<std::string> retained_;
    /// Subjects stored on the device that are not to play or refresh in this process: named by the erasure note, or the note could not be read.
    std::set<std::string> withheld_;
    /// Owners whose merge check the store refused to record; touched under the identity lock only.
    std::set<std::string> owedOwners_;
    /// A sign-in finished and the store refused its meta record: read back as written (no kept age answers, not signed out by the player); touched under the identity lock only.
    bool owedSignedIn_ = false;
    mutable std::mutex stateMutex_;
    std::optional<StoredTokens> tokens_;
    /// Tokens (or a sign-out) the store refused to take: written again before the next read of the stored tokens, and read from here meanwhile.
    /// `over` is the stored record the write was to replace and `ended` the session a removal was for: the write is made again only while the store
    /// still holds `over`, so what another client wrote since (another player, or a newer generation of the same one) is never overwritten or removed.
    struct Unsaved
    {
        std::optional<StoredTokens> next;
        std::optional<StoredTokens> over;
        std::optional<EndedSession> ended;
    };
    std::optional<Unsaved> unsaved_;
    /// Deleted accounts the game was told of in this process; touched under `stateMutex_`.
    std::set<std::string> announced_;
    std::atomic<int> generation_{0};
    std::atomic<bool> merging_{false};
    std::atomic<int> intents_{0};
};
}  // namespace krtu::detail
