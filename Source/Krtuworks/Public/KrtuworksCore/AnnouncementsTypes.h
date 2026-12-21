#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "KrtuworksCore/Export.h"
#include "KrtuworksCore/Json.h"

namespace krtu
{
struct KRTU_API AnnouncementImage
{
    std::string url;
    int width = 0;
    int height = 0;
};

struct KRTU_API AnnouncementButton
{
    std::string label;
    /// `url`: an https address, opened only on a press, in the system browser. `deeplink`: the game's own text, opened by nothing.
    std::string kind;
    std::string target;
};

/// One announcement in the player's language. Body text is plain: keep its line breaks, add no markup. `read`,
/// `closed` and `popupEnded` are the inbox's (false in a window page).
struct KRTU_API AnnouncementItem
{
    std::string id;
    std::string title;
    std::string body;
    /// The language given: the exact tag asked for, else the language alone, else the announcement's default.
    std::string locale;
    std::optional<AnnouncementImage> image;
    std::optional<AnnouncementButton> button;
    int priority = 0;
    std::string startsAt;
    /// The popup's end.
    std::string endsAt;
    std::string inboxUntil;
    std::optional<std::string> buttonUntil;
    int repeatHours = 24;
    /// The server's proof it gave this announcement to this player; the SDK sends it back with every event.
    std::string ticket;
    bool read = false;
    bool closed = false;
    /// The popup's time is over; the announcement stays in the inbox until `inboxUntil`.
    bool popupEnded = false;
};

struct KRTU_API AnnouncementPopup
{
    /// The window's pages, in order. None: no window.
    std::vector<AnnouncementItem> pages;
    /// More announcements wait for a later launch.
    bool more = false;
    int unreadCount = 0;
};

struct KRTU_API AnnouncementInbox
{
    std::vector<AnnouncementItem> items;
    int unreadCount = 0;
    /// True for the copy kept on this device (no server answer now): it may not be current, and its buttons do not work.
    bool stale = false;
};

/// What the server says about an announcement on screen. `state`: visible (`item` is its current form) · hidden,
/// withdrawn, scheduled (that surface's time has not begun), ended (that surface's time is over), unknown: take it off
/// the screen · deferred: keep it, its button off, ask again. A state this SDK does not know is taken off too.
struct KRTU_API AnnouncementCheck
{
    std::string id;
    std::string surface;
    std::string state;
    std::optional<AnnouncementItem> item;
};

/// What a button press may open; the game opens it (a URL in the system browser, a deeplink in its own way).
struct KRTU_API AnnouncementAction
{
    std::string id;
    std::string kind;
    std::string target;
};

struct KRTU_API AnnouncementSettings
{
    int openRefreshSeconds = 50;
    int offlineDays = 7;
    std::int64_t settingsVersion = 0;
};

struct KRTU_API AnnouncementsFlushResult
{
    int sent = 0;
    std::optional<std::string> stoppedBy;
};

/// The announcement values as JSON in the server's shape, for the engine's generic calls.
KRTU_API Json toJson(const AnnouncementItem& item);

KRTU_API Json toJson(const AnnouncementPopup& popup);

KRTU_API Json toJson(const AnnouncementInbox& inbox);

KRTU_API Json toJson(const AnnouncementCheck& check);

/// An open window or "Announcements" section (Client::openAnnouncementWindow / openAnnouncementInbox). While it is open
/// its announcements are checked by id every `openRefreshSeconds` (the first round at once, on the SDK's own thread),
/// each round within `60 - openRefreshSeconds` seconds: a withdrawn, scheduled, ended or hidden one leaves the screen, a
/// visible one takes its current text and button, one that could not be confirmed keeps its place with its button off.
/// An announcement not confirmed for 60 seconds loses its button whatever the network does. A button press asks the
/// server first (at most 2 seconds) and opens at most once; a press before the screen's first check waits for that
/// check, and one the server does not answer in time leaves the announcement uncertain (its button off). Answers are applied per announcement, newest request first.
/// A copyable handle; every call is safe from any thread, and does nothing once the screen or the SDK is closed.
class KRTU_API AnnouncementScreen
{
public:
    struct State;
    explicit AnnouncementScreen(std::shared_ptr<State> state);

    /// A screen over fixed announcements, with no SDK behind it: nothing is asked of the server, refreshed or sent. A game
    /// lays out its own look with it, and the engine checks draw the ready-made screens with it. `stale` marks every
    /// announcement as not confirmed (its button off). A press gives the action of the button as it is and closes the screen.
    static AnnouncementScreen sample(const std::string& surface, const std::vector<AnnouncementItem>& items, bool stale = false);

    /// `popup` (the window) or `inbox` (the "Announcements" section).
    std::string surface() const;
    /// The announcements on the screen now, in order.
    std::vector<AnnouncementItem> items() const;
    bool isOpen() const;
    /// The page (window) or the announcement (section) the player has open now.
    std::optional<std::string> current() const;
    /// True when the announcement could not be confirmed lately: show "may not be up to date", its button off.
    bool uncertain(const std::string& id) const;
    /// The button to draw for the announcement now: none after its end or while it is uncertain.
    std::optional<AnnouncementButton> button(const std::string& id) const;
    /// True once a check of this screen confirmed the announcement (a press before that waits for the first check).
    bool confirmed(const std::string& id) const;
    /// Called (on the SDK's thread) whenever the screen's announcements change.
    void setChangedHandler(std::function<void()> handler);
    /// The player is on this page (window: seen, once per page) or opened this announcement (section: read).
    void show(const std::string& id);
    /// The player left it (back to the list): a press still waiting for its answer opens nothing.
    void show(std::nullopt_t);
    /// True while the screen shows an offline copy (a section opened without an answer): cleared by the first successful read.
    bool stale() const;
    /// The player pressed the button of `id`: a press before the screen's first check waits for it, then the server is
    /// asked (at most 2 seconds; blocks, call it off the game thread). The action comes back only while the announcement is still there with a button, the screen is still
    /// open and the player still on it, with the button's CURRENT target; nothing: open nothing and show "This
    /// announcement is no longer available". A press in the window closes it.
    std::optional<AnnouncementAction> press(const std::string& id);
    /// Closes the screen; a window closes the pages the player looked at.
    void close();
    /// One refresh round now (the SDK runs them itself; tests and tools).
    void round();

private:
    std::shared_ptr<State> state_;
};
}  // namespace krtu
