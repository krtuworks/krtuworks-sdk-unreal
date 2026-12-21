#include "UiBrowserSignIn.h"

#include "UiScreens.h"
#include "UiSignInThreads.h"

namespace krtu::detail
{
Player UiBrowserSignIn::run(const CancelToken& external)
{
    Client& client = context_.client();
    UiHost& host = context_.host();
    const UiOptions& options = context_.options();
    CancelToken inner;
    UiMailbox box;
    UiShower shower(host);
    UiWaiter finisher;
    finisher.start(inner, [&client, &options, &box, inner] {
        UiSignInEvent done;
        try
        {
            done.player = client.signInWithBrowser(
                [&options, &box](const std::string& address) {
                    options.openUrl(address);
                    UiSignInEvent opened;
                    opened.kind = UiSignInEvent::Kind::Opened;
                    opened.url = address;
                    box.post(std::move(opened));
                },
                inner);
            done.kind = UiSignInEvent::Kind::Signed;
        }
        catch (...)
        {
            done.kind = UiSignInEvent::Kind::Failed;
            done.error = std::current_exception();
        }
        box.post(std::move(done));
    });
    std::string url;
    const auto showWaiting = [&host, &box, &shower, &url] {
        const UiScreen screen = waitingScreen(url);
        shower.start([&host, &box, screen](const CancelToken& dismiss) {
            UiSignInEvent answered;
            answered.answer = host.show(screen, dismiss);
            box.post(std::move(answered));
        });
    };
    for (;;)
    {
        if (external.cancelled()) inner.cancel();
        const auto event = box.next(std::chrono::milliseconds(50));
        if (!event) continue;
        switch (event->kind)
        {
        case UiSignInEvent::Kind::Opened:
            url = event->url;
            showWaiting();
            break;
        case UiSignInEvent::Kind::Answered:
            if (event->answer.kind == UiAnswerKind::Reopen)
            {
                options.openUrl(url);
                showWaiting();
            }
            else if (event->answer.kind == UiAnswerKind::Cancel)
            {
                inner.cancel();
            }
            break;
        case UiSignInEvent::Kind::Signed:
            return *event->player;
        case UiSignInEvent::Kind::Failed:
            std::rethrow_exception(event->error);
        }
    }
}
}  // namespace krtu::detail
