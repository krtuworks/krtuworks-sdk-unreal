#pragma once



#include "KrtuworksCore/AnnouncementsTypes.h"
#include "KrtuworksCore/BugsTypes.h"
#include "KrtuworksCore/CrashesTypes.h"
#include "KrtuworksCore/EventsTypes.h"
#include "KrtuworksCore/Export.h"
#include "KrtuworksCore/Json.h"
#include "KrtuworksCore/ProgressTypes.h"

namespace krtu
{
struct KRTU_API SendResult
{
    ProgressFlushResult progress;
    CrashFlushResult crashes;
    BugFlushResult bugs;
    FlushResult events;
    AnnouncementsFlushResult announcements;
};

struct KRTU_API WaitingCounts
{
    int events = 0;
    int progress = 0;
    int bugReports = 0;
    int crashReports = 0;
    int announcementEvents = 0;
};
}  // namespace krtu
