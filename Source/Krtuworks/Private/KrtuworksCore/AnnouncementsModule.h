#pragma once

#include <functional>
#include <mutex>

namespace krtu::detail
{
/// The module's state in this run: the kept config only says what an offline launch shows, a read of the server says
/// more. Its mutex is a leaf: `wentOff` runs after it is released.
class AnnouncementsModule
{
public:
    /// A request carries the module's state as it was when it went out; its answer applies only while that still holds.
    struct Ticket
    {
        int generation = 0;
        bool verified = false;
    };

    /// The code of the answer that says the module is off.
    static constexpr const char* offCode = "module_disabled";

    /// `wentOff` runs when a read of the server says the module is off.
    explicit AnnouncementsModule(std::function<void()> wentOff) : wentOff_(std::move(wentOff)) {}

    bool isOff();
    Ticket ticketNow();
    /// None from before a real change of the module's state; one sent before this run's first config read only when it
    /// agrees with it.
    bool applies(const Ticket& ticket, bool sawOn);
    /// A config read named the state: true when it is a change (the first read of the run only confirms).
    bool configRead(bool on);
    /// A request answered `module_disabled` and still applies: the module is off until a config read says otherwise.
    void readSaidOff(const Ticket& ticket);

private:
    std::function<void()> wentOff_;
    std::mutex mutex_;
    bool verified_ = false;
    bool onByConfig_ = true;
    bool offByRead_ = false;
    int generation_ = 0;
};
}  // namespace krtu::detail
