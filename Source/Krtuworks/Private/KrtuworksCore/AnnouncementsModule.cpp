#include "AnnouncementsModule.h"

namespace krtu::detail
{
bool AnnouncementsModule::isOff()
{
    std::lock_guard<std::mutex> lock(mutex_);
    return offByRead_ || (verified_ && !onByConfig_);
}

AnnouncementsModule::Ticket AnnouncementsModule::ticketNow()
{
    std::lock_guard<std::mutex> lock(mutex_);
    return Ticket{generation_, verified_};
}

bool AnnouncementsModule::applies(const Ticket& ticket, bool sawOn)
{
    std::lock_guard<std::mutex> lock(mutex_);
    if (ticket.generation != generation_) return false;
    if (!ticket.verified && verified_) return sawOn == onByConfig_;
    return true;
}

bool AnnouncementsModule::configRead(bool on)
{
    std::lock_guard<std::mutex> lock(mutex_);
    offByRead_ = false;
    if (!verified_)
    {
        verified_ = true;
        onByConfig_ = on;
        return false;
    }
    if (on == onByConfig_) return false;
    onByConfig_ = on;
    ++generation_;
    return true;
}

void AnnouncementsModule::readSaidOff(const Ticket& ticket)
{
    if (!applies(ticket, false)) return;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        offByRead_ = true;
    }
    wentOff_();
}
}  // namespace krtu::detail
