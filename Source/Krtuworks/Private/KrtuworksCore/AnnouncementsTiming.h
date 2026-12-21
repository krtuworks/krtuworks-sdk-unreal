#pragma once

#include <cstdint>

#include "Infrastructure.h"

namespace krtu::detail
{
/// The clocks the announcements read: the server's time, the SDK's monotonic time and the device's wall clock (which
/// a host may replace).
class AnnouncementsTiming
{
public:
    AnnouncementsTiming(const Resolved& opts, Clock& clock) : opts_(opts), clock_(clock) {}

    std::int64_t nowSeconds() const { return clock_.serverNowMs() / 1000; }
    std::int64_t serverNowMs() const { return clock_.serverNowMs(); }
    std::int64_t monotonicMs() const { return clock_.monotonicMs(); }
    std::int64_t wall() const { return opts_.wallClockMs ? opts_.wallClockMs() : nowMs(); }

private:
    const Resolved& opts_;
    Clock& clock_;
};
}  // namespace krtu::detail
