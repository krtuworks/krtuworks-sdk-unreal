#include "Announcements.h"

namespace krtu::detail
{
Announcements::Announcements(const Resolved& opts, Api& api, KeyValueStore& store, Clock& clock, Deps deps)
    : opts_(opts),
      deps_(std::move(deps)),
      life_(std::make_shared<AnnouncementsLife>()),
      timing_(opts, clock),
      wire_(opts, deps_.session),
      copies_(opts.clientId, store),
      tickets_(copies_),
      module_([this] { readWentOff(); }),
      badges_(deps_.subject, [this] { return module_.isOff(); }),
      screens_(life_, timing_, deps_.subject, [this](std::function<void()> work) { post(std::move(work)); }),
      queue_(store, copies_, tickets_, timing_, wire_, AnnouncementsQueue::Deps{deps_.consent, deps_.sendSoon, deps_.log}),
      window_(api, copies_, module_, tickets_, badges_, queue_, timing_, wire_,
          AnnouncementsWindow::Deps{deps_.subject, deps_.gateClosed, [this] { return stopped_.load(); },
              [this](std::function<void()> work) { post(std::move(work)); }, [this](const std::string& owner) { arrive(owner); }}),
      inboxReads_(api, copies_, module_, tickets_, badges_, timing_, wire_,
          AnnouncementsInboxReads::Deps{deps_.subject, [this] { return stopped_.load(); }, deps_.moduleInConfig}),
      checks_(api, copies_, module_, tickets_, timing_, wire_),
      sender_(api, queue_, copies_, module_, badges_, timing_, wire_, deps_.subject, [this] { return stopped_.load(); }, deps_.log),
      marks_(deps_.subject, timing_, copies_, window_, inboxReads_, queue_)
{
    life_->owner = this;
}

Announcements::~Announcements()
{
    stop();
}

void Announcements::stop()
{
    if (stopped_.exchange(true)) return;
    screens_.closeAll();
    {
        std::unique_lock<std::mutex> lock(life_->mutex);
        life_->alive = false;
        life_->idle.wait(lock, [this] { return life_->calls == 0; });
    }
    worker_.stop();
}

void Announcements::post(std::function<void()> work)
{
    if (stopped_.load()) return;
    worker_.post(std::move(work));
}

// ── What the screens ask ────────────────────────────────────────────────

bool Announcements::moduleOff()
{
    return module_.isOff();
}

int Announcements::refreshSeconds()
{
    return copies_.refreshSeconds();
}

std::int64_t Announcements::serverNowMs() const
{
    return timing_.serverNowMs();
}

std::optional<std::string> Announcements::subjectNow() const
{
    return deps_.subject();
}

std::int64_t Announcements::monotonicMs() const
{
    return timing_.monotonicMs();
}

void Announcements::screenClosed(const AnnouncementScreen::State* state)
{
    screens_.closed(state);
}

// ── The module switch ───────────────────────────────────────────────────

void Announcements::readWentOff()
{
    badges_.zeroAll();
    badges_.tell();
    screens_.moduleChanged(false);
}

void Announcements::configRead(bool on)
{
    const bool changed = module_.configRead(on);
    if (changed && !on) badges_.zeroAll();
    badges_.tell();
    if (!changed) return;
    screens_.moduleChanged(on);
    // Back on: the badge and the inbox are read again in this run (no window outside a launch).
    if (on && deps_.subject()) post([this] { quietly([this] { inbox(); }); });
}

// ── A player's arrival ──────────────────────────────────────────────────

void Announcements::arrive(const std::string& owner)
{
    copies_.loadShared();
    if (!badges_.knows(owner))
    {
        const auto copy = copies_.load(owner);
        tickets_.remember(owner, ann::copyItems(copy));
        badges_.seed(owner, ann::intOf(copy, "unreadCount", 0));
    }
    if (deps_.subject() == owner) badges_.tell();
    window_.beginLaunchRead(owner);
}

void Announcements::playerChanged()
{
    window_.end();
    screens_.forgetAll();
    badges_.tell();
}

// ── Reads ───────────────────────────────────────────────────────────────

AnnouncementPopup Announcements::popup()
{
    return window_.popup();
}

AnnouncementInbox Announcements::inbox()
{
    return inboxReads_.get();
}

std::vector<AnnouncementCheck> Announcements::check(const std::vector<std::pair<std::string, std::string>>& items, std::optional<std::int64_t> timeoutMs)
{
    const auto owner = deps_.subject();
    if (!owner) throw Error("signed_out", "No player is signed in.");
    return checks_.check(*owner, items, timeoutMs);
}

std::vector<AnnouncementCheck> Announcements::checkTickets(const std::string& owner, const std::vector<std::tuple<std::string, std::string, std::string>>& items,
    std::optional<std::int64_t> budgetMs, const std::function<void(const std::vector<AnnouncementCheck>&)>& take)
{
    return checks_.checkTickets(owner, items, budgetMs, take);
}

int Announcements::unreadCount()
{
    return badges_.count();
}

void Announcements::setChangedHandler(std::function<void(int)> handler)
{
    badges_.setChangedHandler(std::move(handler));
}

AnnouncementSettings Announcements::settings()
{
    return copies_.settings();
}

// ── Screens ─────────────────────────────────────────────────────────────

AnnouncementScreen Announcements::openWindow(const std::vector<AnnouncementItem>& pages, bool markFirstSeen)
{
    auto screen = screens_.open("popup", pages, false);
    std::vector<std::string> ids;
    for (const auto& page : pages) ids.push_back(page.id);
    quietly([this, &ids] { markOffered(ids); });
    if (!pages.empty() && markFirstSeen) screen.show(pages.front().id);
    // The first round at once (a page withdrawn while the read was on its way leaves within it).
    post([screen]() mutable { quietly([&screen] { screen.round(); }); });
    return screen;
}

AnnouncementScreen Announcements::openInbox(const std::vector<AnnouncementItem>& items, bool stale)
{
    auto screen = screens_.open("inbox", items, stale);
    if (!stale) post([screen]() mutable { quietly([&screen] { screen.round(); }); });
    return screen;
}

void Announcements::tick()
{
    screens_.tick();
}

void Announcements::foreground()
{
    screens_.reloadInboxes([this] { return inbox(); });
}

// ── What the player did, and the queue ──────────────────────────────────

void Announcements::markOffered(const std::vector<std::string>& ids)
{
    marks_.offered(ids);
}

void Announcements::markSeen(const std::string& id, const std::string& surface)
{
    marks_.seen(id, surface);
}

void Announcements::click(const std::string& id, const std::string& surface)
{
    marks_.clicked(id, surface);
}

void Announcements::close(const std::vector<std::string>& ids, const std::string& surface)
{
    marks_.closed(ids, surface);
}

int Announcements::waiting()
{
    const auto owner = deps_.subject();
    return owner ? static_cast<int>(queue_.entries(*owner).size()) : 0;
}

AnnouncementsFlushResult Announcements::flush()
{
    return sender_.flush();
}

bool Announcements::due()
{
    return sender_.due();
}

// ── Owners ──────────────────────────────────────────────────────────────

void Announcements::move(const std::string& from, const std::string& to)
{
    if (from == to) return;
    queue_.move(from, to);
    copies_.mergeRecord(from, to);
}

void Announcements::drop(const std::string& owner)
{
    badges_.remove(owner);
    allOf({[&] { queue_.drop(owner); }, [&] { copies_.remove(owner); }});
}
}  // namespace krtu::detail
