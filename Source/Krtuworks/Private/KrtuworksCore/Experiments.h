#pragma once

#include <functional>
#include <map>
#include <mutex>
#include <optional>
#include <string>
#include <vector>

#include "Api.h"
#include "RemoteConfig.h"

namespace krtu::detail
{
/// The player's A/B groups: the value each experiment's config key has for this player. `mutex_` guards `values_` and is a leaf.
class Experiments
{
public:
    Experiments(Api& api, RemoteConfig& config, std::function<std::optional<std::string>()> subject);

    /// Asks the server; another player coming in while the answer is on its way leaves their groups alone.
    std::vector<Experiment> refresh();
    /// The player's group value for `key` while the A/B module is on, else the app's own config value.
    Json value(const std::string& key) const;
    /// The next player starts from the app's own values.
    void forget();

private:
    Api& api_;
    RemoteConfig& config_;
    std::function<std::optional<std::string>()> subject_;
    mutable std::mutex mutex_;
    std::map<std::string, Json> values_;
};
}  // namespace krtu::detail
