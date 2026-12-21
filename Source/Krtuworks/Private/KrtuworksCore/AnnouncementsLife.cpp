#include "AnnouncementsLife.h"

namespace krtu::detail
{
AnnouncementsUse::AnnouncementsUse(const std::shared_ptr<AnnouncementsLife>& life) : life_(life)
{
    if (!life_) return;
    std::lock_guard<std::mutex> lock(life_->mutex);
    if (!life_->alive) return;
    ++life_->calls;
    owner_ = life_->owner;
}

AnnouncementsUse::~AnnouncementsUse()
{
    if (!owner_) return;
    std::lock_guard<std::mutex> lock(life_->mutex);
    --life_->calls;
    life_->idle.notify_all();
}
}  // namespace krtu::detail
