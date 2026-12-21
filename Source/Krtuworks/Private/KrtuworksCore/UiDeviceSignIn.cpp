#include "UiDeviceSignIn.h"

#include "UiScreens.h"
#include "UiSignInThreads.h"

namespace krtu::detail
{
namespace
{
/// The state of one device sign-in: the screen shown, the thread that waits for its answer and the one that waits for the approval.
class DeviceAttempt
{
public:
    explicit DeviceAttempt(UiContext& context) : context_(context), shower_(context.host()) {}

    /// Shows the code of `next` and starts waiting for its approval; a code shown before is replaced.
    void begin(const DeviceLink& next)
    {
        ++generation_;
        screen_ = deviceScreen(next, false);
        screen_.expiresAtMs = context_.nowMs() + static_cast<std::int64_t>(next.expiresIn) * 1000;
        shower_.start([this, shown = screen_, generation = generation_](const CancelToken& dismiss) {
            UiSignInEvent answered;
            answered.generation = generation;
            answered.answer = context_.host().show(shown, dismiss);
            box_.post(std::move(answered));
        });
        const CancelToken token;
        finisher_.start(token, [this, token, next, generation = generation_] {
            UiSignInEvent done;
            done.generation = generation;
            try
            {
                done.player = context_.client().finishDeviceLink(next, token);
                done.kind = UiSignInEvent::Kind::Signed;
            }
            catch (...)
            {
                done.kind = UiSignInEvent::Kind::Failed;
                done.error = std::current_exception();
            }
            box_.post(std::move(done));
        });
    }

    void stopWaiting() { finisher_.stop(); }

    /// The next event of the code on the screen now; nothing when none came or it belongs to a code that was replaced.
    std::optional<UiSignInEvent> next()
    {
        const auto event = box_.next(std::chrono::milliseconds(50));
        if (!event || event->generation != generation_) return std::nullopt;
        return event;
    }

    /// The code stopped working: the screen offers only New code and Cancel.
    void expire()
    {
        screen_.expired = true;
        context_.host().update(screen_);
    }

private:
    UiContext& context_;
    UiMailbox box_;
    UiShower shower_;
    UiWaiter finisher_;
    int generation_ = 0;
    UiScreen screen_;
};
}  // namespace

Player UiDeviceSignIn::run(const CancelToken& external)
{
    DeviceAttempt attempt(context_);
    attempt.begin(context_.client().startDeviceLink(context_.options().deviceName));
    for (;;)
    {
        if (external.cancelled())
        {
            attempt.stopWaiting();
            throw Cancelled();
        }
        const auto event = attempt.next();
        if (!event) continue;
        switch (event->kind)
        {
        case UiSignInEvent::Kind::Answered:
            if (event->answer.kind == UiAnswerKind::Cancel)
            {
                attempt.stopWaiting();
                throw Cancelled();
            }
            if (event->answer.kind == UiAnswerKind::NewCode)
            {
                attempt.stopWaiting();
                attempt.begin(context_.client().startDeviceLink(context_.options().deviceName));
            }
            break;
        case UiSignInEvent::Kind::Signed:
            return *event->player;
        case UiSignInEvent::Kind::Failed:
            try
            {
                std::rethrow_exception(event->error);
            }
            catch (const Error& err)
            {
                if (err.code() != "expired_token") throw;
                attempt.expire();
            }
            break;
        case UiSignInEvent::Kind::Opened:
            break;
        }
    }
}
}  // namespace krtu::detail
