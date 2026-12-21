#pragma once

#include <optional>
#include <string>
#include <vector>

#include "KrtuworksCore/EventsTypes.h"
#include "KrtuworksCore/Export.h"
#include "KrtuworksCore/Json.h"

namespace krtu
{
struct KRTU_API BugDropped
{
    std::string reportId;
    std::string code;
    /// Only the screenshot was refused; the report is in.
    bool screenshotOnly = false;
};

struct KRTU_API BugFlushResult
{
    int sent = 0;
    /// Reports or screenshots the server refused for good; they are not sent again.
    std::vector<BugDropped> dropped;
    std::optional<std::string> stoppedBy;
};

/// A bug report from the player (the categories are a fixed menu).
struct KRTU_API BugReportInput
{
    /// CRASH, GAMEPLAY, GRAPHICS, AUDIO, PERFORMANCE, CONTROLS, TEXT or OTHER.
    std::string category = "OTHER";
    /// What the player wrote, 1-4000 characters.
    std::string description;
    /// A picture of the screen (the bytes of a PNG, JPEG or WebP, at most 5 MB); the player may leave it out.
    std::optional<std::string> screenshot;
    /// Where the player is; the level in play when not given.
    std::optional<std::string> level;
    std::optional<EventPosition> position;
    /// The frame rate now; the last one the performance family told when not given.
    std::optional<double> fps;
    /// The session that ended in a crash this answers "What happened?" about (`CrashedLastTime::sessionId`): the crash's issue lists the report.
    std::optional<std::string> crashSessionId;
};

/// A report as its player sees it: never the notes, the assignee or the labels.
struct KRTU_API BugReportView
{
    std::string id;
    std::string category;
    std::optional<std::string> description;
    std::string platform;
    std::string build;
    std::string createdAt;
    bool screenshot = false;
    /// NEW, INVESTIGATING, RESOLVED, CANNOT_REPRODUCE or DUPLICATE; a duplicate shows its original's.
    std::string status;
    std::optional<std::string> fixedIn;
    std::optional<std::string> fixedAt;
    bool duplicate = false;

    static BugReportView fromJson(const Json& json);
};
}  // namespace krtu
