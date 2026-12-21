#include "AnnouncementsScreen.h"

#include "Announcements.h"

#include <algorithm>
#include <chrono>
#include <thread>

namespace krtu
{
using detail::Announcements;
using detail::AnnouncementsUse;

AnnouncementScreen::AnnouncementScreen(std::shared_ptr<State> state) : state_(std::move(state)) {}

std::string AnnouncementScreen::surface() const
{
    return state_->surface;
}

std::vector<AnnouncementItem> AnnouncementScreen::items() const
{
    std::lock_guard<std::mutex> lock(state_->mutex);
    std::vector<AnnouncementItem> out;
    for (const auto& e : state_->entries) out.push_back(e.item);
    return out;
}

bool AnnouncementScreen::isOpen() const
{
    std::lock_guard<std::mutex> lock(state_->mutex);
    return state_->open;
}

std::optional<std::string> AnnouncementScreen::current() const
{
    std::lock_guard<std::mutex> lock(state_->mutex);
    return state_->shown;
}

AnnouncementScreen AnnouncementScreen::sample(const std::string& surface, const std::vector<AnnouncementItem>& items, bool stale)
{
    auto state = std::make_shared<State>();
    state->surface = surface;
    state->sample = true;
    for (const auto& item : items) state->entries.push_back(State::Entry{item, stale, 0, 0, true});
    state->fromCopy = stale;
    if (surface == "popup" && !items.empty()) state->shown = items.front().id;
    return AnnouncementScreen(state);
}

bool AnnouncementScreen::uncertain(const std::string& id) const
{
    if (state_->sample)
    {
        std::lock_guard<std::mutex> lock(state_->mutex);
        for (const auto& e : state_->entries)
        {
            if (e.item.id == id) return e.uncertain;
        }
        return false;
    }
    AnnouncementsUse use(state_->life);
    const auto now = use ? use->monotonicMs() : 0;
    std::lock_guard<std::mutex> lock(state_->mutex);
    for (const auto& e : state_->entries)
    {
        if (e.item.id == id) return e.uncertain || !use || (e.checked && now - e.confirmedAt > Announcements::confirmedForMs);
    }
    return false;
}

std::optional<AnnouncementButton> AnnouncementScreen::button(const std::string& id) const
{
    if (uncertain(id)) return std::nullopt;
    if (state_->sample)
    {
        std::lock_guard<std::mutex> lock(state_->mutex);
        for (const auto& e : state_->entries)
        {
            if (e.item.id == id) return e.item.button;
        }
        return std::nullopt;
    }
    AnnouncementsUse use(state_->life);
    if (!use) return std::nullopt;
    std::optional<AnnouncementItem> item;
    {
        std::lock_guard<std::mutex> lock(state_->mutex);
        for (const auto& e : state_->entries)
        {
            if (e.item.id == id) item = e.item;
        }
    }
    return item ? Announcements::buttonAt(*item, use->serverNowMs()) : std::nullopt;
}

bool AnnouncementScreen::confirmed(const std::string& id) const
{
    std::lock_guard<std::mutex> lock(state_->mutex);
    for (const auto& e : state_->entries)
    {
        if (e.item.id == id) return e.checked;
    }
    return false;
}

void AnnouncementScreen::setChangedHandler(std::function<void()> handler)
{
    std::lock_guard<std::mutex> lock(state_->mutex);
    state_->changed = std::move(handler);
}

bool AnnouncementScreen::stale() const
{
    std::lock_guard<std::mutex> lock(state_->mutex);
    return state_->fromCopy;
}

void AnnouncementScreen::show(std::nullopt_t)
{
    // The player left it (back to the list): a press still waiting for its answer opens nothing.
    std::lock_guard<std::mutex> lock(state_->mutex);
    if (state_->open) state_->shown.reset();
}

void AnnouncementScreen::show(const std::string& id)
{
    {
        std::lock_guard<std::mutex> lock(state_->mutex);
        if (!state_->open || std::none_of(state_->entries.begin(), state_->entries.end(), [&](const auto& e) { return e.item.id == id; })) return;
        state_->shown = id;
    }
    AnnouncementsUse use(state_->life);
    if (use) detail::quietly([&] { use->markSeen(id, state_->surface); });
}

namespace
{
/// Takes one check answer into the screen when it is newer than what the announcement last took.
void applyCheck(const std::shared_ptr<AnnouncementScreen::State>& state, const AnnouncementCheck& result, int request, std::int64_t now)
{
    std::function<void()> told;
    {
        std::lock_guard<std::mutex> lock(state->mutex);
        if (!state->open) return;
        auto entry = std::find_if(state->entries.begin(), state->entries.end(), [&](const auto& e) { return e.item.id == result.id; });
        if (entry == state->entries.end() || request <= entry->applied) return;
        entry->applied = request;
        if (result.state == "visible" && result.item)
        {
            entry->item = *result.item;
            entry->uncertain = false;
            entry->confirmedAt = now;
            entry->checked = true;
        }
        else if (result.state == "deferred")
        {
            entry->uncertain = true;
        }
        else
        {
            if (state->shown == result.id) state->shown.reset();
            state->entries.erase(entry);
        }
        state->decided.notify_all();
        told = state->changed;
    }
    if (told) detail::quietly(told);
}

using Entry = AnnouncementScreen::State::Entry;

/// The entry of `id` and whether the screen is still open and has given no action; the caller holds the screen's mutex.
bool live(AnnouncementScreen::State& state, const std::string& id, Entry*& found)
{
    found = nullptr;
    for (auto& e : state.entries)
    {
        if (e.item.id == id) found = &e;
    }
    return state.open && !state.acted && found != nullptr;
}

/// A sample screen gives its button's action at once.
std::optional<AnnouncementAction> pressSample(AnnouncementScreen::State& state, const std::string& id)
{
    std::lock_guard<std::mutex> lock(state.mutex);
    const auto entry = std::find_if(state.entries.begin(), state.entries.end(), [&](const auto& e) { return e.item.id == id; });
    if (!state.open || state.acted || entry == state.entries.end() || entry->uncertain || !entry->item.button) return std::nullopt;
    state.acted = true;
    state.open = false;
    state.decided.notify_all();
    return AnnouncementAction{id, entry->item.button->kind, entry->item.button->target};
}

/// The window's first check has not decided this announcement yet: waits for it (it may take the announcement away). False when the press ends.
bool awaitFirstCheck(AnnouncementScreen::State& state, const std::string& id, std::chrono::milliseconds budget)
{
    Entry* entry = nullptr;
    std::unique_lock<std::mutex> lock(state.mutex);
    state.decided.wait_for(lock, budget, [&] { return !live(state, id, entry) || entry->checked || entry->uncertain; });
    return live(state, id, entry) && entry->checked;
}

/// No answer in time: the announcement is uncertain, its button off, until a round confirms it.
void markUncertain(AnnouncementScreen::State& state, const std::string& id, int request)
{
    std::function<void()> told;
    {
        std::lock_guard<std::mutex> lock(state.mutex);
        Entry* entry = nullptr;
        if (live(state, id, entry) && entry->applied < request && !entry->uncertain)
        {
            entry->uncertain = true;
            state.decided.notify_all();
            told = state.changed;
        }
    }
    if (told) detail::quietly(told);
}

/// Takes the action and closes the screen in one step, before anything else runs: no second press gets one. The action comes from the entry as
/// the screen holds it now: a newer check that took the button off, changed its target or made the announcement uncertain has already been
/// applied, and an older answer must not open what it said. `seen` gets the ids the screen held.
std::optional<AnnouncementButton> takeAction(AnnouncementScreen::State& state, const std::string& id, int request, std::int64_t serverNowMs, std::vector<std::string>& seen)
{
    std::lock_guard<std::mutex> lock(state.mutex);
    if (!state.open || state.acted || state.shown != id) return std::nullopt;
    Entry* current = nullptr;
    for (auto& e : state.entries)
    {
        if (e.item.id == id) current = &e;
    }
    if (current == nullptr || current->uncertain || !current->checked || current->applied < request) return std::nullopt;
    const auto pressed = Announcements::buttonAt(current->item, serverNowMs);
    if (!pressed) return std::nullopt;
    state.acted = true;
    state.open = false;
    state.decided.notify_all();
    for (const auto& e : state.entries) seen.push_back(e.item.id);
    return pressed;
}
}  // namespace

std::optional<AnnouncementAction> AnnouncementScreen::press(const std::string& id)
{
    if (state_->sample) return pressSample(*state_, id);
    AnnouncementsUse use(state_->life);
    if (!use) return std::nullopt;
    Entry* entry = nullptr;
    bool checked = false;
    {
        std::lock_guard<std::mutex> lock(state_->mutex);
        if (!live(*state_, id, entry)) return std::nullopt;
        checked = entry->checked;
    }
    if (!button(id)) return std::nullopt;
    if (!checked && !awaitFirstCheck(*state_, id, std::chrono::milliseconds(static_cast<std::int64_t>(60 - use->refreshSeconds()) * 1000 + Announcements::pressCheckMs))) return std::nullopt;
    if (!button(id)) return std::nullopt;
    std::tuple<std::string, std::string, std::string> asked;
    int request = 0;
    {
        std::lock_guard<std::mutex> lock(state_->mutex);
        if (!live(*state_, id, entry)) return std::nullopt;
        asked = std::make_tuple(id, entry->item.ticket, state_->surface);
        request = ++state_->requests;
    }
    std::optional<AnnouncementCheck> answer;
    const auto state = state_;
    try
    {
        use->checkTickets(state->subject, {asked}, Announcements::pressCheckMs, [&](const std::vector<AnnouncementCheck>& results) {
            for (const auto& r : results)
            {
                if (r.id != id) continue;
                answer = r;
                applyCheck(state, r, request, use->monotonicMs());
            }
        });
    }
    catch (const Error&)
    {
        // unanswered: below
    }
    if (!answer)
    {
        markUncertain(*state_, id, request);
        return std::nullopt;
    }
    if (use->subjectNow() != state_->subject || answer->state != "visible" || !answer->item) return std::nullopt;
    std::vector<std::string> seen;
    const auto pressed = takeAction(*state_, id, request, use->serverNowMs(), seen);
    if (!pressed) return std::nullopt;
    use->screenClosed(state_.get());
    detail::quietly([&] { use->click(id, state_->surface); });
    if (state_->surface == "popup") detail::quietly([&] { use->close(seen, "popup"); });
    if (use->subjectNow() != state_->subject) return std::nullopt;
    return AnnouncementAction{id, pressed->kind, pressed->target};
}

void AnnouncementScreen::close()
{
    std::vector<std::string> seen;
    {
        std::lock_guard<std::mutex> lock(state_->mutex);
        if (!state_->open) return;
        state_->open = false;
        state_->decided.notify_all();
        for (const auto& e : state_->entries) seen.push_back(e.item.id);
    }
    AnnouncementsUse use(state_->life);
    if (!use) return;
    use->screenClosed(state_.get());
    if (state_->surface == "popup") detail::quietly([&] { use->close(seen, "popup"); });
}

void AnnouncementScreen::round()
{
    AnnouncementsUse use(state_->life);
    if (!use) return;
    const auto started = use->monotonicMs();
    const int refresh = use->refreshSeconds();
    std::vector<std::tuple<std::string, std::string, std::string>> order;
    int request = 0;
    {
        std::lock_guard<std::mutex> lock(state_->mutex);
        state_->roundQueued = false;
        // The next round counts from this one's start.
        state_->nextRoundAt = started + static_cast<std::int64_t>(refresh) * 1000;
        if (!state_->open) return;
        request = ++state_->requests;
        std::vector<const State::Entry*> sorted;
        for (const auto& e : state_->entries) sorted.push_back(&e);
        std::stable_sort(sorted.begin(), sorted.end(), [](const State::Entry* a, const State::Entry* b) { return a->uncertain && !b->uncertain; });
        for (const auto* e : sorted) order.emplace_back(e->item.id, e->item.ticket, state_->surface);
    }
    if (use->moduleOff()) return;
    std::set<std::string> answered;
    const auto state = state_;
    try
    {
        use->checkTickets(state->subject, order, static_cast<std::int64_t>(60 - refresh) * 1000, [&](const std::vector<AnnouncementCheck>& results) {
            for (const auto& r : results)
            {
                answered.insert(r.id);
                applyCheck(state, r, request, use->monotonicMs());
            }
        });
    }
    catch (const Error&)
    {
        // unanswered: below
    }
    std::function<void()> told;
    {
        std::lock_guard<std::mutex> lock(state_->mutex);
        for (auto& e : state_->entries)
        {
            if (answered.count(e.item.id) == 0 && e.applied < request && !e.uncertain)
            {
                e.uncertain = true;
                state_->decided.notify_all();
                told = state_->changed;
            }
        }
    }
    if (told) detail::quietly(told);
}
}  // namespace krtu
