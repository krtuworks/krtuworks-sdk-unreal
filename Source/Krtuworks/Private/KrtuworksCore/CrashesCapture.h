#pragma once

#include <cstddef>
#include <cstdint>
#include <deque>
#include <mutex>
#include <string>
#include <vector>

#include "CrashesContext.h"
#include "CrashesModel.h"

namespace krtu::detail
{
/// What the app did before a crash: the last events, the log lines and the frames of the screen, each kept with the owner it was made
/// under (a report takes only its own owner's). `mutex_` guards all of it and is a leaf.
class CrashesCapture
{
public:
    /// What a report of one owner carries from the history at `now`.
    struct Snapshot
    {
        std::vector<Json> breadcrumbs;
        std::string log;
        std::vector<Json> replay;
    };

    explicit CrashesCapture(const CrashesContext& context) : context_(context) {}

    /// A frame taken at `takenMs` is of the last 15 seconds before `now`: after minutes in the background the ring holds no frames of the crash.
    static bool frameFresh(std::int64_t takenMs, std::int64_t now);

    void noteEvent(const WireEvent& event);
    void log(const std::string& message);
    /// A frame of the screen (a JPEG) into the ring of the last 15 seconds; ignored while the frames are not wanted. The frame belongs
    /// to the player of the call.
    void addFrame(const std::string& image, bool wanted, int framesPerSecond);
    /// The history of `who`; the frames only with `withFrames`.
    Snapshot snapshot(const std::string& who, bool withFrames, std::int64_t now);
    void clearFrames();
    /// The launch closed: no frame is kept any more.
    void end();
    void move(const std::string& from, const std::string& to);
    void drop(const std::string& owner);

private:
    struct NotedEvent
    {
        std::string owner;
        Json entry;
    };
    struct NotedLine
    {
        std::string owner;
        std::string line;
    };
    struct Frame
    {
        std::string owner;
        std::int64_t takenMs = 0;
        std::string at;
        std::string image;
    };

    const CrashesContext& context_;
    std::mutex mutex_;
    bool ended_ = false;
    std::vector<NotedEvent> events_;
    std::vector<NotedLine> logLines_;
    std::size_t logBytes_ = 0;
    std::deque<Frame> frames_;
};
}  // namespace krtu::detail
