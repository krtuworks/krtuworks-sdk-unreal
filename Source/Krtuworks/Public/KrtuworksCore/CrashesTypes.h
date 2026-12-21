#pragma once

#include <optional>
#include <string>
#include <vector>

#include "KrtuworksCore/EventsTypes.h"
#include "KrtuworksCore/Export.h"
#include "KrtuworksCore/Json.h"
#include "KrtuworksCore/Options.h"

namespace krtu
{
struct KRTU_API CrashDropped
{
    std::string reportId;
    std::string code;
    /// `report`, `screenshot` or `replay`: a picture or the frames refused leave the report in.
    std::string part;
};

struct KRTU_API CrashFlushResult
{
    int sent = 0;
    /// Reports or their pictures the server refused for good; they are not sent again.
    std::vector<CrashDropped> dropped;
    std::optional<std::string> stoppedBy;
};

/// One frame of a stack, the top first. The core never walks a stack: the game (or the engine layer) names the frames.
struct KRTU_API CrashFrame
{
    std::optional<std::string> function;
    std::optional<std::string> module;
    std::optional<std::string> file;
    std::optional<int> line;
    std::optional<int> column;
    /// The game's own code (not the engine's or a library's).
    std::optional<bool> inApp;
    /// Where the frame is inside its module, `0x1a2b`: what the studio's symbols read.
    std::optional<std::string> moduleOffset;
};

/// A crash the game reports (Client::reportCrash).
/// Whose a crash is, read the moment it happens (Client::crashContext): a report handed to the core later, after a
/// switch of player, still belongs to that player, their session, their statistics choice and their level.
struct KRTU_API CrashContext
{
    CallMoment moment;
    /// The player's statistics were on (false when the moment's player no longer played as it was read).
    bool statistics = false;
    std::optional<std::string> sessionId;
    std::optional<std::string> level;
};

struct KRTU_API CrashInput
{
    /// EXCEPTION (default), NATIVE, HANG or ASSERT. An out-of-memory end is the SDK's own, from the launch marker.
    std::string kind = "EXCEPTION";
    /// The error's type (`std::runtime_error`, `FMyException`), at most 200 characters.
    std::string type;
    /// What it says, at most 2000 characters.
    std::string message;
    /// The stack, the top first (at most 100 frames are kept).
    std::vector<CrashFrame> frames;
    /// True when the game caught it and played on.
    bool handled = true;
    /// The game ended with it (NATIVE and OOM always do).
    bool fatal = false;
    /// The level in play when not given.
    std::optional<std::string> level;
    std::optional<EventPosition> position;
    /// A picture of the screen as it was (the bytes of a JPEG, PNG or WebP, at most 5 MB); kept only while the report may carry pictures.
    std::optional<std::string> screenshot;
    /// The moment the crash happened, when the report is made later (an engine hook hands it over from another
    /// thread): the report is then that moment's player's, with what was true then. Without it, the report is of now.
    std::optional<CrashContext> context;
};

/// The studio's crash settings, from the remote config (the server's defaults before it was read).
struct KRTU_API CrashSettings
{
    /// The picture and the frames before the crash may be taken.
    bool media = true;
    /// 1 or 2.
    int framesPerSecond = 1;
    /// 2 to 30: a main loop that stops this long is a hang.
    int hangSeconds = 5;
};

/// What the engine layer needs to line its own capture up with the SDK's rules.
struct KRTU_API CrashSetup
{
    /// The crashReports module is on and the owner did not switch this build off.
    bool enabled = false;
    /// The player's statistics are on (the crash itself goes either way; where they were and what they did only with it).
    bool statistics = false;
    /// The picture and the frames are wanted now: enabled, statistics on and the studio's crash media on.
    bool media = false;
    CrashSettings settings;
    /// The open play session, if any.
    std::optional<std::string> sessionId;
};

/// The device's memory as the game knows it; `lowMemory` is a warning that the device ran low (the launch counts as out of memory only if it ends within a minute of it).
struct KRTU_API CrashMemory
{
    std::optional<int> usedMb;
    std::optional<int> availableMb;
    bool lowMemory = false;
};

/// A crash issue as its player sees it: whether it is fixed, and in which build.
struct KRTU_API CrashIssueView
{
    std::string id;
    std::string title;
    /// NEW, INVESTIGATING, RESOLVED or IGNORED.
    std::string status;
    std::optional<std::string> fixedIn;
    std::optional<std::string> fixedAt;
    std::string lastReportedAt;

    static CrashIssueView fromJson(const Json& json);
};

/// The last launch of this app on this device ended without closing, in front of the player.
struct KRTU_API CrashedLastTime
{
    /// When it was last seen alive.
    std::string at;
    std::string build;
    /// The report sent for it (an out-of-memory end), if any.
    std::optional<std::string> reportId;
    /// Two launches in a row ended so within their first 30 seconds: the game may start in a safe mode.
    bool crashLoop = false;
    /// Judged after the start: a launch that still looked alive when this one began (a relaunch within 30 seconds of its end) had its time up later. The moment to ask
    /// the player what happened or to start in a safe mode has passed.
    bool late = false;
    /// The player of the launch that ended; empty when nobody was signed in.
    std::optional<std::string> subject;
    /// That launch's session, when it had one: a "What happened?" answer names it.
    std::optional<std::string> sessionId;
};
}  // namespace krtu
