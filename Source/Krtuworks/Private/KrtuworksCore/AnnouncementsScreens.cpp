#include "AnnouncementsScreens.h"

#include <algorithm>

#include "Infrastructure.h"

namespace krtu::detail
{
namespace
{
void tell(const std::function<void()>& handler)
{
    if (handler) quietly(handler);
}

void postRound(const std::function<void(std::function<void()>)>& post, const std::shared_ptr<AnnouncementScreen::State>& state)
{
    AnnouncementScreen screen(state);
    post([screen]() mutable { quietly([&screen] { screen.round(); }); });
}
}  // namespace

AnnouncementsScreens::AnnouncementsScreens(std::shared_ptr<AnnouncementsLife> life, AnnouncementsTiming& timing, std::function<std::optional<std::string>()> subject,
    std::function<void(std::function<void()>)> post)
    : life_(std::move(life)), timing_(timing), subject_(std::move(subject)), post_(std::move(post))
{
}

std::vector<std::shared_ptr<AnnouncementScreen::State>> AnnouncementsScreens::now()
{
    std::lock_guard<std::mutex> lock(mutex_);
    std::vector<std::shared_ptr<AnnouncementScreen::State>> out;
    for (const auto& weak : screens_)
    {
        if (auto state = weak.lock()) out.push_back(std::move(state));
    }
    return out;
}

void AnnouncementsScreens::closed(const AnnouncementScreen::State* state)
{
    std::lock_guard<std::mutex> lock(mutex_);
    screens_.erase(std::remove_if(screens_.begin(), screens_.end(), [state](const auto& weak) {
        const auto held = weak.lock();
        return !held || held.get() == state;
    }), screens_.end());
}

AnnouncementScreen AnnouncementsScreens::open(const std::string& surface, const std::vector<AnnouncementItem>& items, bool stale)
{
    const auto owner = subject_();
    if (!owner) throw Error("signed_out", "No player is signed in.");
    auto state = std::make_shared<AnnouncementScreen::State>();
    state->life = life_;
    state->subject = *owner;
    state->surface = surface;
    const auto now = timing_.monotonicMs();
    for (const auto& item : items) state->entries.push_back(AnnouncementScreen::State::Entry{item, stale, 0, now, false});
    state->fromCopy = stale;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        screens_.push_back(state);
    }
    return AnnouncementScreen(state);
}

void AnnouncementsScreens::closeAll()
{
    for (const auto& state : now())
    {
        std::lock_guard<std::mutex> lock(state->mutex);
        state->open = false;
        state->decided.notify_all();
    }
}

void AnnouncementsScreens::forgetAll()
{
    closeAll();
    std::lock_guard<std::mutex> lock(mutex_);
    screens_.clear();
}

void AnnouncementsScreens::moduleChanged(bool on)
{
    for (const auto& state : now())
    {
        std::function<void()> told;
        {
            std::lock_guard<std::mutex> lock(state->mutex);
            if (!state->open) continue;
            if (!on)
            {
                state->entries.clear();
                state->shown.reset();
                state->decided.notify_all();
                told = state->changed;
            }
            else state->nextRoundAt = 0;
        }
        tell(told);
    }
}

void AnnouncementsScreens::tick()
{
    const auto at = timing_.monotonicMs();
    for (const auto& state : now())
    {
        {
            std::lock_guard<std::mutex> lock(state->mutex);
            if (!state->open || state->roundQueued || at < state->nextRoundAt) continue;
            state->roundQueued = true;
        }
        postRound(post_, state);
    }
}

void AnnouncementsScreens::reloadInboxes(const std::function<AnnouncementInbox()>& read)
{
    for (const auto& state : now())
    {
        if (state->surface != "inbox") continue;
        std::weak_ptr<AnnouncementScreen::State> weak = state;
        post_([this, weak, read] {
            quietly([this, &weak, &read] {
                const auto fresh = read();
                const auto held = weak.lock();
                if (!held || fresh.stale) return;
                std::function<void()> told;
                {
                    std::lock_guard<std::mutex> lock(held->mutex);
                    if (!held->open) return;
                    held->fromCopy = false;
                    const int request = ++held->requests;
                    held->entries.clear();
                    for (const auto& item : fresh.items) held->entries.push_back(AnnouncementScreen::State::Entry{item, false, request, timing_.monotonicMs(), false});
                    held->nextRoundAt = 0;
                    if (held->shown && std::none_of(held->entries.begin(), held->entries.end(), [&](const auto& e) { return e.item.id == *held->shown; })) held->shown.reset();
                    told = held->changed;
                }
                tell(told);
            });
        });
    }
}
}  // namespace krtu::detail
