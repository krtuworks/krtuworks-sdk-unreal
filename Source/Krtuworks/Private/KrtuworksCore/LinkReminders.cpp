#include "LinkReminders.h"

#include <algorithm>

namespace krtu::detail
{
LinkReminders::LinkReminders(const Resolved& opts, KeyValueStore& store, Identity& identity, RemoteConfig& config, SessionKeeper& sessions, ClientHandlers& handlers)
    : opts_(opts), store_(store), identity_(identity), config_(config), sessions_(sessions), handlers_(handlers)
{
}

void LinkReminders::remind(const std::string& reason)
{
    const auto current = identity_.player();
    const auto handler = handlers_.linkReminder.get();
    if (!current || current->kind != PlayerKind::Guest || !handler) return;
    const auto setting = config_.get("linkReminder");
    if (setting.getBool("enabled") == std::optional<bool>(false)) return;
    const auto key = "krtu:" + opts_.clientId + ":linkReminder:" + current->subject;
    bool show = false;
    {
        // The counted play time and the shown mark are one record: read and written back under the section of every copy of the game on this store.
        const auto held = NamedLocks::take(key + ":lock", store_);
        auto state = getJson(store_, key).value_or(Json::object());
        if (!state.isObject()) state = Json::object();
        auto playSeconds = state.getInt("playSeconds").value_or(0);
        {
            std::lock_guard<std::mutex> lock(mutex_);
            const auto active = sessions_.activeSeconds();
            playSeconds += (std::max)(static_cast<std::int64_t>(0), active - countedActive_);
            countedActive_ = active;
        }
        state["playSeconds"] = playSeconds;
        bool due = false;
        if (reason == "first_achievement" && state.getBool("achievement") != std::optional<bool>(true))
        {
            due = true;
            state["achievement"] = true;
        }
        if (reason == "first_save" && state.getBool("save") != std::optional<bool>(true))
        {
            due = true;
            state["save"] = true;
        }
        if (reason == "play_time") due = static_cast<double>(playSeconds) >= setting.getNumber("afterMinutes").value_or(30) * 60;
        const auto quietMs = static_cast<std::int64_t>(setting.getNumber("everyDays").value_or(3) * 86400000.0);
        const auto now = nowMs();
        const auto shownAt = state.getInt("shownAt");
        show = due && (!shownAt || now - *shownAt >= quietMs);
        if (show) state["shownAt"] = now;
        putJson(store_, key, state);
    }
    if (show) quietly([this, &current, &handler, &reason] { handlers_.tellAbout(current->subject, [&handler, &reason] { handler(reason); }); });
}
}  // namespace krtu::detail
