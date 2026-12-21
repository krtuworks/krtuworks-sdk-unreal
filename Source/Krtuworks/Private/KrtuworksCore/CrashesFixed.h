#pragma once

#include <optional>
#include <string>
#include <vector>

#include "CrashesContext.h"
#include "ToldFixes.h"

namespace krtu::detail
{
/// The player's crash issues the server has marked fixed, and which of those the game was told: the device keeps, once a crash of the
/// player's is known here, the ids it told (`ToldFixes`: the game's callback runs with no section held, and a fix being told is never told again meanwhile).
class CrashesFixed
{
public:
    struct Told
    {
        std::vector<CrashIssueView> fixed;
        std::vector<std::string> told;
    };

    CrashesFixed(const Resolved& opts, KeyValueStore& store, Api& api, const CrashesContext& context)
        : opts_(opts), api_(api), context_(context), told_(store, [this](const std::string& who) { return key(who); })
    {
    }

    /// The issues fixed since the last look; the first look of a player on this device (`told` unknown) tells nothing.
    static Told newlyFixed(const std::vector<CrashIssueView>& issues, const std::optional<std::vector<std::string>>& told);

    /// This device keeps a record of the player's fixes once a crash of theirs is known here (a report made, an end seen): its fixes are then told.
    void keepRecord(const std::optional<std::string>& player);
    /// The player's crash issues in this app, newest first; fixes not told yet are told.
    std::vector<CrashIssueView> mine();
    /// At a player's arrival: only when this device keeps a record for them.
    void checkFixed();
    void drop(const std::string& owner);

private:
    std::string key(const std::string& who) const;

    const Resolved& opts_;
    Api& api_;
    const CrashesContext& context_;
    ToldFixes told_;
};
}  // namespace krtu::detail
