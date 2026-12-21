#include "StatsConsent.h"

namespace krtu::detail
{
StatsConsent::StatsConsent(const Resolved& opts, KeyValueStore& store, Api& api, std::function<std::optional<std::string>()> subject, std::function<bool()> someonePlays)
    : opts_(opts), store_(store), api_(api), subject_(std::move(subject)), someonePlays_(std::move(someonePlays))
{
}

std::string StatsConsent::key() const
{
    return keyOf(subject_().value_or(anonOwner));
}

std::string StatsConsent::keyOf(const std::string& owner) const
{
    return "krtu:" + opts_.clientId + ":optout:" + owner;
}

void StatsConsent::read()
{
    const auto choiceKey = key();
    std::uint64_t turn = 0;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        turn = ++turn_;
    }
    // Another player came in, the choice was set, or a newer read started while this one waited: it is not theirs.
    // The save is made under the same lock as the check, so a later choice's save is never overtaken by it.
    const auto apply = [&](bool value, bool save) {
        std::lock_guard<std::mutex> lock(mutex_);
        if (turn_ != turn || key() != choiceKey) return false;
        optedOut_.store(value);
        if (save) store_.set(choiceKey, value ? "true" : "false");
        return true;
    };
    // A player with nothing kept on this device is on until the server says otherwise (and counts in no announcement statistics).
    const auto kept = store_.get(choiceKey);
    const auto keptVersion = store_.get(choiceKey + ":version");
    if (!apply(kept == std::optional<std::string>("true"), false)) return;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (turn_ != turn || key() != choiceKey) return;
        consentKnown_ = kept.has_value();
        consentVersion_.reset();
        if (keptVersion)
        {
            const auto parsed = Json::parse(*keptVersion);
            if (parsed && parsed->isInteger()) consentVersion_ = parsed->asInt();
        }
    }
    if (!someonePlays_()) return;
    const auto answer = api_.player("/v1/me/telemetry-opt-out", PlayerCall());
    const auto version = answer.body().getInt("consentVersion");
    if (!apply(answer.body().getBool("optedOut") == std::optional<bool>(true), true)) return;
    std::lock_guard<std::mutex> lock(mutex_);
    if (turn_ != turn || key() != choiceKey) return;
    consentKnown_ = true;
    consentVersion_ = version;
    if (version) store_.set(choiceKey + ":version", std::to_string(*version));
    else store_.remove(choiceKey + ":version");
}

bool StatsConsent::get()
{
    read();
    return optedOut_.load();
}

void StatsConsent::set(bool optOut)
{
    PlayerCall call;
    call.method = "PUT";
    call.json = Json::object({{"optedOut", optOut}});
    const auto choiceKey = key();
    const auto answer = api_.player("/v1/me/telemetry-opt-out", call);
    const auto version = answer.body().getInt("consentVersion");
    std::lock_guard<std::mutex> lock(mutex_);
    ++turn_;
    // The choice is the player's who made it: one who signed in meanwhile keeps their own.
    if (key() == choiceKey)
    {
        optedOut_.store(optOut);
        consentKnown_ = true;
        consentVersion_ = version;
    }
    store_.set(choiceKey, optOut ? "true" : "false");
    if (version) store_.set(choiceKey + ":version", std::to_string(*version));
    else store_.remove(choiceKey + ":version");
}

std::pair<bool, std::optional<std::int64_t>> StatsConsent::forAnnouncements()
{
    std::lock_guard<std::mutex> lock(mutex_);
    if (!consentKnown_) return {false, std::nullopt};
    return {!optedOut_.load(), consentVersion_};
}

void StatsConsent::forget()
{
    std::lock_guard<std::mutex> lock(mutex_);
    ++turn_;
    optedOut_.store(false);
    consentKnown_ = false;
    consentVersion_.reset();
}
}  // namespace krtu::detail
