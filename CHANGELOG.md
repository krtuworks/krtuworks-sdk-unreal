# Changelog

All notable changes to the Krtuworks plugin for Unreal Engine. Versions follow semantic versioning; a breaking change is marked **Breaking**.

## Unreleased

## 1.2.0 - 2026-12-06

### Added
- Economy: `Client::economyInventory()` reads the player's slots, waiting abilities, wallets, owned items and season and keeps a copy on the device; `economyKeptInventory()` gives that copy with `stale` set (for showing only); `setEconomyChangedHandler` is called each time a server answer replaces it. Answers are kept in the order their requests started: a late answer to an older read never takes back a newer balance or slot. Balances are decimal text: show them as they are and never do arithmetic on them as numbers. Requests that overlap, even from two clients sharing one store, make the copy read again, and an answer whose balance may be the older one is reported as stale until that read has answered. An answer to a read during which a fill succeeded may predate the fill: it replaces nothing and leaves the copy marked to be read again until a read that started after the fill has answered.
- `Client::economyCatalog()`: every product with its contents and, in a Steam session linked to the player's account, the offer for the player's wallet, or why it cannot be bought (`unavailable`).
- `Client::purchase(productKey, offerId, language)`: the whole real-money purchase on Steam. It opens the purchase, waits for the Steam overlay's answer, sends it and follows the purchase until it ends. It blocks, so call it off the game thread. The result is a final status, or `PENDING` when it is not known yet; the next launch settles every purchase the device started and never cancels one. A second call for the same player while one runs is refused with `purchase_in_progress`. If the player changes during the purchase it ends with `context_changed` and Steam's answer is not sent.
- The purchase steps on their own (`startPurchase`, `sendAuthorization`, `syncPurchase`, `cancelPurchase`), the reads `getPurchase` and `purchases`, and `fillSlot(index, itemKey)` for a token fill (a repeat of a fill whose answer was lost is charged nothing). `NOT_COMPLETED` means the order was not completed: show the player `Purchase::supportUrl`. A fill that may have reached the server (a cut or missing answer, a timeout, a 5xx) marks the kept copy to be read again and counts as a write for the reads in flight, as a successful fill does; the mark clears only with a read that started afterwards. A refusal the server answered (4xx) does not. A read's answer and the check whether a fill finished during it are now decided in one step, so a fill that finishes just then can no longer let an older answer replace the newer copy.
- A fill whose answer was lost is sent again by the SDK itself, with the same request id, slot version and item, until the server's terminal answer is known: it answers the stored result when it processed the first send (charged once, `replayed`) and performs the fill when the first never arrived. A refusal (4xx) ends it. The fill stays pending per player and slot (dropped when that player signs out); a second `fillSlot` of the slot joins it, another item waits for it. Until it ends, no read of the inventory is taken as fresh (`stale` stays true, the copy stays marked). If the repeats run out, the error reaches the caller; the next `economyInventory()` (one repeat before it reads) or `fillSlot` of the slot sends it again.
- A slot fill is written to the store before its first send and removed on the terminal answer, so a process killed before any answer leaves it: the next start (or the next `economyInventory` or `fillSlot` of any client sharing the store) sends the same request again if it is younger than 10 minutes (`Options::pendingFillMaxAgeMs`); an older one is dropped and the inventory is read for the server's truth. While a fill is pending its slot has `pendingFill` set (in `economyInventory`, `economyKeptInventory` and the changed handler) so the game can show "result pending"; no read is fresh until it ends.
- A pending fill's age limit (10 minutes, `Options::pendingFillMaxAgeMs`) is checked before every send of the repeat loop, not only when the record is opened: a fill that would be sent after the limit ends with `fill_expired`, its record is removed and the inventory is read for the server's truth. A record dated in the future (the device clock was set back) counts as expired. The choice of a slot's fill and the claim of its record are one step under the store lock: two clients sharing a store never send two fills for one slot; a fill of another item waits for the pending one and never replaces its record, one of the same item joins it.
- A fill that ends with `fill_expired` reads the inventory once, independently and without sending the fill again, so the change handler receives the server's state; the error is the same, and if that read fails the copy stays marked stale.
- The `Call` node's `economyInventory`, `economyKeptInventory`, `economyCatalog`, `purchase`, `startPurchase`, `sendAuthorization`, `syncPurchase`, `cancelPurchase`, `getPurchase`, `purchases` and `fillSlot`.
- `PlatformPurchases` (`PlatformServices::purchases()`), implemented by `SteamAchievementSync`. An answer that comes before the game waits for it is kept for 15 minutes; an answer for another AppID is dropped.
- `SteamBackend::appId()` (`SteamUtils()->GetAppID()`), with a default of 0 (unknown). The KrtuworksSteam plugin implements it. A backend of your own that does not keeps working; only real-money purchases are refused (`platform_not_supported`), because Steam's answers could not be told from another app's.
- `purchases` in the module switches.
- Announcements (the `announcements` module): `Client::announcementsPopup()` gives the window's pages for a cold launch (the launch's own read, if it answered within 3 seconds; never from the copy; nothing while a gate screen is up, offline or with the module off) and, at a later natural pause, only announcements that were not a page yet in this launch. `announcementsInbox()` gives the "Announcements" section, revalidated with its ETag (a late answer to an older read never brings back what a newer one removed); offline it is the kept copy with `stale` set, without what passed its own end, and nothing once older than the server's `offlineDays`.
- `Client::announcementsUnread()` and `setAnnouncementsChangedHandler`: the section's unread badge (0 while the module is off).
- `announcementsMarkOffered(ids)`, `announcementsMarkSeen(id, surface)`, `announcementsClick(id, surface)` and `announcementsClose(ids, surface)` record what the player did. They wait on the device and are sent with the rest, in pieces the server allows, one request at a time; a close or a click is never dropped for room, and only the pages the player looked at are closed. Each event carries the player's statistics choice and its version as this device last read it (unknown counts in no statistics).
- `openAnnouncementWindow(pages)` and `openAnnouncementInbox(items)` give an open screen (`AnnouncementScreen`) that checks its announcements while it is open (a withdrawn, scheduled, ended or hidden one leaves, a changed one updates, one that could not be confirmed keeps its place with its button off, and loses its button after a minute without the server's word) and asks the server before a button opens anything (`press(id)`: blocks up to 2 seconds, the current target; a screen gives at most one action and closes with it; a press before the screen's first check waits for it, then carries on; a press the server does not answer in time leaves that announcement's button off, `uncertain(id)`). `confirmed(id)` tells whether the screen's check has confirmed an announcement; `AnnouncementScreen::sample(surface, items, stale)` gives a screen over fixed announcements with no server, for previews and tests. `announcementsCheck(items)` asks the same for a screen the game draws itself.
- The `Call` node's `announcementsPopup`, `announcementsInbox`, `announcementsUnread`, `announcementsCheck`, `announcementsMarkOffered`, `announcementsMarkSeen`, `announcementsClick`, `announcementsClose` and `flushAnnouncements`.
- `announcements` in the module switches; `SendResult::announcements` and `WaitingCounts::announcementEvents`.
- Ready-made announcement screens (Slate): `UKrtuworksSubsystem::ShowAnnouncements` and the Blueprint node Show Announcements open the launch window (one window, its pages a carousel with arrows, dots, Left/Right and LB/RB; one close: ×, Esc or B; each page's one button); `ShowAnnouncementInbox` and the node Show Announcement Inbox open the "Announcements" section (the list with unread ones marked, one announcement read in full, an offline copy marked "May be out of date" with its buttons off). Both give back the pressed button's action (`FKrtuworksAnnouncementAction`, `OnPressed` / `OnClosed`): an https address is already open in the browser, a deep link is the game's to follow. The window takes each page's height up to the screen, waits up to 3 seconds for the first page's picture, ignores A and Enter for half a second after it appears, shows controller glyphs only after controller input, and greys a button with "May be out of date" when the server does not answer. In C++, `UiController::showAnnouncements()` / `showAnnouncementInbox()` with a `UiHost` that draws them (`drawsAnnouncements`, `announcements`, `announcementInbox`).
- Ready-made screens: `UiScale` in Project Settings and `UKrtuworksSubsystem::SetUiScale`: 1 is the size made for a 1280x800 screen; unset, the screens follow the viewport. Whatever the scale, the smallest text never goes under the Steam Deck minimum. `FKrtuworksUiTheme::Light()` gives the light colours.
- `krtu::ServerBots` and `MakeServerBots(Slug, ClientId, ClientSecret)` (server targets and the editor only, `UE_SERVER` or `WITH_EDITOR`; a Game or Client target does not contain them): draws bots from the bot pool with the app's server credential. `draw(BotDrawInput)` gives `BotDrawResult` (`drawId`, `bots`, `requested`, `available`); every error carries the draw's id (`ServerBots::drawIdOf(error)`), so a call that got a network error or a 503 is repeated with that `drawId` and returns the same bots.

### Fixed
- Ready-made screens followed the engine's DPI curve, so on a Steam Deck (1280x800) their smallest text (the account chip's second line, controller glyphs, the domain name, save card details) was about 11 to 14 px, under Valve's Deck Verified minimum. They now size themselves from the viewport whatever the game's DPI curve, every text is at least 17.5 px at 1280x800, and they grow with the screen like a game's interface.
- The estimate of the server's clock no longer goes backwards: an answer to an earlier request that arrives after a later one's no longer replaces the offset the later one taught (it made offline expiry and copy age read late by the network delay).

## 1.1.1 - 2026-12-04

### Changed
- No change in this package: the SDK packages share one version, and this one fixes the Unity package.

## 1.1.0 - 2026-12-02

### Added
- Crash reports (the `crashReports` module). `Client::reportCrash` (C++), `ReportCrash` on the subsystem and the `Call` node's `reportCrash {type, message}` report a crash the game caught; the crash itself (type, message, frames, device, memory, build, session) always goes, the level, the place, the last events and log lines only while the player's statistics are on. A report waits on the device and is sent when it can be, like a bug report.
- Fatal crashes: the plugin gives Unreal's crash reporter the session, build, platform and statistics choice of every launch (`FGenericCrashContext::SetGameData`), and Project Settings > Plugins > Krtuworks SDK > Crash Reporter Url (from the console's crash settings page) is written to `DataRouterUrl` under `[CrashReportClient]` in `Config/DefaultEngine.ini` by the editor. "Include Crash Reporter" must be on in Packaging settings.
- Ensures are reported with their stack (`OnHandleSystemEnsure`); errors logged at Error or Fatal verbosity go to the report's log lines; hangs of the game thread while the game is in front are reported once a minute (the studio's threshold, 5 seconds by default); a low-memory warning marks the launch with its time. `bCaptureCrashes` (default on) in Project Settings turns this engine side off.
- A report carries a picture of the screen and the last 15 seconds as small frames while the player's statistics and the studio's crash media are on (`Client::addCrashFrame`, `Client::crashSetup`). `Client::crashContext()` reads whose a crash is where it happens (player, session, statistics choice, level); a report given it in `CrashInput::context` stays that player's even when it is made after another player signed in. The plugin's own ensure, hang and error-line capture uses it. `Client::setPlayerChangingHandler` is called right before another player takes over; the plugin clears the crash reporter's session and statistics choice there, so a hard crash during a switch is never filed under the earlier player. A sign-in or sign-out on another thread waits until the game thread has done that, however long it is busy. A frame older than 15 seconds (after time in the background) is left out, and so is a picture drawn while another player signed in.
- `Client::crashedLastTime` and `GetCrashedLastTime`: how the last launch ended when it ended without closing in front of the player; reported as out of memory only when the device reported low memory in the minute before the launch's last beat, and `bCrashLoop` when two launches in a row ended so within their first 30 seconds.
- `Client::myCrashes`, `Client::setCrashFixedHandler` / `setCrashFixedReceiver`, the `OnCrashFixed` event and the `Call` node's `myCrashes`: the player's crash issues and the build a fix shipped in, told once.
- The validator sends a test crash (`crash_report`).
- After a launch that ended in front of its player, the ready-made screens ask "What happened?" once: a corner prompt, then a form whose answer goes as a `CRASH` bug report (`UiController::askAfterCrash`; `EnsurePlayer` starts it without waiting). Not asked in a crash loop, for another player's crash, or with bug reports off; `bAskAfterCrash` (Project Settings, default on) and `UiOptions::askAfterCrash` turn it off. `CrashedLastTime::subject` and `sessionId` name the player and the session of that launch; the answer names the session (`BugReportInput::crashSessionId`), so the crash's issue lists it. A custom `UiHost` stays as it was: `asksAfterCrash()` says no until it draws the question.

### Changed
- A new guest accepts the current terms `TERMS:v1 PRIVACY:v2` (the Privacy Notice's version 2). A new guest of an earlier SDK version is refused with `terms_required`, which names them; a device that already played is not asked again.
- The validator's `sentry` check is now `crash_report`.
- `Client::flush` also sends crash reports (`SendResult::crashes`), and `Client::waiting` counts them (`crashReports`).

## 1.0.24 - 2026-11-29

### Added
- `Client::setBugFixedReceiver`: like `setBugFixedHandler`, for a game that hands the fix on; it returns whether the fix reached the player, and a fix that did not is told on the next look.
- `Client::playerTurn`: who plays and in which turn (a player who left and came back is a new turn). Inside the link reminder, bug fixed, platform link and platform save conflict handlers, `callMoment().subject` names the player the notice is about.
- `UKrtuworksSubsystem::RunFor`: `Run()` for work whose answer names its own player (signing in, signing out).

### Changed
- Game C++ code that changes the player inside `Run()` (signs out, or signs in as another account while someone plays) now gets `context_changed` on the game thread, though the change itself happened: the answer no longer belongs to the player who made the call. Make such calls through `RunFor()`, which checks the player the answer names. Calls made with nobody playing, and a guest signing in to their own account, are not affected.

### Fixed
- An answer that reaches the game thread after the player changed is no longer handed to the game: the call ends with `context_changed`. The answer belongs to whoever played when the call was made, in that turn: another player taking over, signing out, or the same player leaving and coming back in between all drop it. This covers every async Blueprint node and `Run()` (sign-in, sign-out and the ready-made screens check the player their answer names), and the link reminder, platform link and Steam Cloud save notices are dropped the same way when the player they were decided for no longer plays.
- A call made through an async Blueprint node or `Run()` is made for the player who was playing when the game called. If that player's turn ended before the work started, nothing is made and the call ends with `context_changed`. If another player signs in while the work runs, the work stays the first player's: a `SaveFile` or `ReportBug` is kept for the first player and sent when they are back, and nothing goes with the next player's token.
- `OnBugFixed` counts a fix as told only once it reached the game thread with its player still playing and something bound to it; otherwise the fix is told on the next look.

## 1.0.23 - 2026-11-29

### Fixed
- Two calls to `myBugReports` at once no longer tell the bug-fixed handler the same fix twice, and a handler that calls `myBugReports` again tells nothing more instead of waiting on itself.

## 1.0.22 - 2026-11-29

### Fixed
- A `myBugReports` whose device record was read while the player changed no longer tells the bug-fixed handler the first player's fix while the next one plays, and no longer counts it as told: the first player hears it when they are back. The call itself ends with `context_changed`.
- The statistics choice is saved on the device in order: a save started by an earlier read can no longer land after the player's newer choice from `setTelemetryOptOut` (with a store that may finish writes out of order).

## 1.0.21 - 2026-11-28

### Fixed
- A statistics choice read from the device that came back after the player changed (or after the choice was set) is no longer applied: it could turn statistics back on for a player who had turned them off. This covers `getTelemetryOptOut` and the read made when a player arrives.
- `setTelemetryOptOut` keeps the choice with the player who made it: a player who signed in while it was being saved keeps their own.

## 1.0.20 - 2026-11-28

### Fixed
- A `signOut` that finished after a new sign-in no longer tells the identity handler `signed_out` for it. The notice came after the old token's revocation, so it could reach the game while the new player was signed in, and the SDK then ended that player's session and forgot their choices (a player who had turned statistics off was counted again). It is now told as the old player is forgotten, before the new sign-in.
- A `signOut` that met a new sign-in of the same player no longer ends that sign-in's session. 1.0.19 kept the new sign-in's tokens but still ended the session, which stayed closed until the next config refresh.

## 1.0.19 - 2026-11-28

### Fixed
- `signOut` now signs out the sign-in it was called for. Before, a sign-in made while it was still sending the queue was signed out with it (another player, or the same player signing in again). That sign-in now stays, with its session; the earlier sign-in's refresh token is still revoked. A token refresh meanwhile is the same sign-in and is signed out as before.

## 1.0.18 - 2026-11-28

### Fixed
- Starting a sign-in for a playing guest whose proof cannot be made (offline, refused) now fails with `guest_carry_failed` and starts nothing. Before, it went on without the guest and the guest's progress could be left behind. Retry, or sign in on purpose with `carryGuest` false. A sign-out or another sign-in made while the proof is awaited wins: this sign-in then fails with `context_changed`.
- A 401 `account_merged` or `account_deleted` that answers the call retried after a token refresh now marks the identity, as the first answer does. Before, only the first answer was read.

## 1.0.17 - 2026-11-27

### Fixed
- Quitting the game now delivers the session end. The end is sent while the game thread waits for it, and the HTTP transport completed requests on the game thread, so the wait blocked the very completion it waited for. Requests now complete on the HTTP thread.
- A write made before a player switch (a stat, achievement, score, level or death) stays with the player who made it and keeps the time it was made. Before, the write pipe read the player and the time when it ran, so a write made just before the switch could be filed under the next player.
- The device model is cut to 80 characters, the most the server takes (it was 120): a longer model made every session open and every bug report be refused as a bad request. The core now also trims and cuts every device part and the language tag to the server's limits.
- The next player on Steam has their achievements lined up with Steam as well. Before, the lining up ran once per launch.
- A stat Steam refuses is asked about again after 5 minutes. Before, it was left alone until the game restarted.

## 1.0.16 - 2026-11-27

### Changed
- No change in this package: the SDK packages share one version, and this one fixes the JavaScript SDK and the Unity package.

## 1.0.15 - 2026-11-27

### Fixed
- Switching the `sessions` module off, or the build off altogether (`ALL`), while the session open is still on its way now ends the session the late answer names and sends no heartbeat. Before, the late answer opened the session and it kept its heartbeats until a later config read. A failed open waiting for its retry stops as well.
- Switching the build off altogether (`ALL`) now also ends an open session at the next config read, as switching the `sessions` module off does.

## 1.0.14 - 2026-11-27

### Fixed
- A session whose open answered after the player left, was merged or was waiting for deletion is ended on the server. Before, it stayed open for 30 minutes and counted as live play and against the open-session limit.
- Queued items wait 15 minutes only for a refusal that can lift (a frozen app, a merge, a ban, a module or build switched off). Before, any failed credential refresh waited that long, so a short outage delayed events, saves and reports by a quarter of an hour.
- A failed session open is no longer retried while the build is switched off altogether (`ALL`).
- Events refused because the app does not ship on the platform yet (`platform_not_registered`) are kept and sent again after the 15 minute wait, so they arrive once the platform is added. Before, the whole batch (up to 500 events) was dropped. The on-device limits (50 000 events, 20 MiB, 30 days) still apply.

## 1.0.13 - 2026-11-27

### Fixed
- Switching the `sessions` module on or off takes effect on the next config read, with no new build: on opens the player's session, off ends it and its heartbeats.

## 1.0.12 - 2026-11-26

### Changed
- No change in this package: the SDK packages share one version, and this one fixes the JavaScript SDK in the browser.

## 1.0.11 - 2026-11-26

### Added
- `samplePosition` (C++, Blueprint `Sample Position`): the game reports where the player is as often as it likes; at most one `position_sample` per `PositionSampleSeconds` (default 10) of active play goes out with the seconds since the one before, for the time heat map.

### Fixed
- The `position_sample` event belongs to its own module switch, `positions`, as on the server, and only a game sends it. Before, the SDK counted it as one of the app's own events: with `customEvents` off it was dropped, and with `customEvents` on it was sent even while the server's switch was off.

## 1.0.10 - 2026-11-26

### Fixed
- Phone sign-in on Android: a late return from an earlier sign-in is no longer taken as the answer to the sign-in now waiting. Before, only the app's return scheme was checked, so the earlier sign-in's return could complete the new one with the wrong result.

## 1.0.9 - 2026-11-26

### Fixed
- An A/B group's value (`value`) is used only while the `abTests` module is on; switching the module off now gives the config's own value.
- A new player starts without the last player's A/B values and statistics choice (an answer that arrives after the player changed is not applied); before, `value` and `track` kept the previous player's until fresh answers came.
- `shutdown()` while a session open is still on its way: the late answer no longer brings the session back, and the session it names is ended.

## 1.0.8 - 2026-11-26

### Fixed
- A queued write is never dropped while the refusal can lift. An error from getting or refreshing the player's token (for example a frozen app answering `app_suspended` to the refresh) and the codes `app_suspended`, `account_merged`, `account_merging`, `sanctioned`, `account_deletion_pending`, `switched_off` and `module_disabled` keep the event batch, the bug report and its screenshot, and the save upload on the device; the next try waits for Retry-After, else 15 minutes. Before, a refused refresh deleted them. Only a refusal of the body itself drops it.
- `account_deleted` (401) signs the player out (`signed_out`, reason `account_deleted`) and drops that player's queued events, progress, bug reports and saves.
- A 200 answer for the remote config that is not a JSON object (a captive portal's page) is a failed fetch: the kept copy stays and nothing is stored.
- A 409 `app_transferring` or `account_merging` on a bug report's screenshot keeps the screenshot for a later try. A stored screenshot that cannot be read is let go and the report is sent without it; an unexpected error in the report flush no longer stops the events after it.
- A failed session open is tried again (growing wait, at once when the network is back), never given up for the rest of the run.
- An open level attempt belongs to its player: after a player change `levelComplete`, `levelFail`, `levelCheckpoint` and `death` no longer count under the new player.
- A score refused with `module_disabled` is parked for the rest of the flush instead of being sent again every round.
- Events the store could not take stay in memory until it can; the event age limit and the Retry-After date use the server's clock (the offset the SDK keeps), not the device clock; the conflict screen's "Newer" mark too.
- The Steam Cloud sync is bound to the player it started for: a player change mid-sync sends nothing under the new player.
- A Steam ticket that was asked for and never sent (the call failed before it left) is cancelled. A Steam guest on a new PC is found by the ticket without the age screen; the server asks for the birth date only for a new Steam account.
- A bug in the guest sign-in: the stored age answers are written under the lock; an age the server refused for good (`too_young`, `invalid_birth_date`) is no longer retried at every launch, and newer accepted terms replace the stored ones. Stale sign-in records are swept; a sign-out by another instance is reported.
- A replayed `file_conflict` carries the slot's current version (`details()["current"]`), so the choice screen can open.
- On shutdown the events kept in memory are written first, before waiting for the background loop.
- Android: a device with no browser no longer crashes the game when sign-in opens the browser; the sign-in ends with `browser_unavailable`. A build from a clean checkout stops when `AppSlug` is missing from `DefaultGame.ini` instead of shipping a sign-in that cannot return.
- iOS: a Keychain delete that fails is reported, so a sign-out cannot leave the tokens behind unnoticed.

### Added
- `IdentityChange` types `merging` and `merging_ended`: told once when the server is merging the player's account and once when calls go through again.
- Settings saves (`saveSettings`) are written at most once every 30 seconds per slot; the newest content wins and goes when the app pauses or stops (`FileVersion::queued` while it waits). A `429 too_many_writes` is retried after Retry-After.
- `firstLaunch: "online"` in `krtuworks-config.json`: `Gate::firstLaunchOffline` is set while the very first launch cannot reach the server, and `EnsurePlayer` shows "connect to play" with Try again.
- `Client::serverOffsetMs()`, `PlatformServices::cancelWebApiTicket`, `Error::authLayer()` and `Error::waitsForLater()`.

## 1.0.7 - 2026-11-25

### Fixed
- A bug report carries only its own player's recent events, log lines and frame rate. Before, after a switch to another account in the same run, the new player's report took the previous player's events and log lines too. What was recorded before anyone signed in goes to the first player, like the events queue.
- A different player signed in by another tab or instance sharing the same storage is now taken up like a sign-in here: the identity change is reported and a session opens for that player. Before, the SDK switched to that player silently. A plain token refresh by another tab stays silent.
- The log a bug report attaches is now also limited by its size in the request, so a log full of control characters can no longer push a report over the server's size limit.
- On iOS, a second sign-in started while the first was still open ends the first one as cancelled. Before, the first call could wait forever, and its later cancel could close the second sign-in's page.

## 1.0.6 - 2026-11-25

### Fixed
- The save screens answer only for the player who opened them. Before, when the player signed out or another account signed in while the "which save to keep" screen was open, the choice and the save could reach the new account. Now `save`, `chooseSave` and `resolveMergedSaves` end with `context_changed` and nothing is saved, and the Steam Cloud screen is dropped: the copy waits for its own player.
- On Android, a key kept unsealed because the Android Keystore failed once stayed unsealed for good. Now every launch seals the same key again once the Keystore works, and the saved sign-in stays. Before Android 6.0 there is no Keystore and the key stays as it was.
- An error while applying a Steam Cloud save choice no longer ends the game; it is written to the log.

## 1.0.5 - 2026-11-25

### Added
- Ready-made screens, built in Slate (no assets to import): the `Ensure Player` node (C++ `UKrtuworksSubsystem::EnsurePlayer`) shows the age and terms screen before a new guest, a screen for players under 13 (the game goes on offline and the screen is not shown again until their 13th birthday), the screen for newer terms, and an error screen with Try again and Keep playing. Signing in (`Sign In (Ready-made Screens)`, or "Sign in with Krtuworks ID" on the age screen) follows the platform: the system browser with a waiting screen (Open the page again, Cancel) on desktops, the system sheet on iOS and Android, a code, the address and a QR code on consoles (a new code replaces the old on the same screen; an expired code asks for a new one). `GetUi()->save(...)` shows both saves when another device saved first and does what the player picks (`SetSaveDescriber` adds the game's own chapter, play time or picture to each card), and the same screen asks which save to keep when Steam Cloud holds a different copy. A guest gets the "link a Krtuworks ID" prompt in a corner when the SDK says it is time. The `Krtuworks Sign-in Button` and `Krtuworks Account Chip` widgets go in any UMG layout. Every screen works with a gamepad and a keyboard (focus, Accept, Back). Colours, corners and font are `Theme` in Project Settings > Plugins > Krtuworks SDK (`SetUiTheme` at runtime), every sentence can be replaced (`TextOverrides`, localizable), and a game that draws its own screens gets the same models through `krtu::UiController` and its own `krtu::UiHost`.

## 1.0.4 - 2026-11-22

### Fixed
- A late `account_merged` answer for a player who already left no longer signs out the player who plays now. Before, when a call made for one account was answered after the player had switched to another, the new player's tokens were dropped and the app was told of a merge that was not theirs. Now only the merged player is signed out; its queues still wait for the merge check.
- A session reports only its own time in use. Before, a session opened after another one (a new player, a session the server closed after 30 minutes) started from the whole launch's time, so its first heartbeat could claim an hour of play the session never had. `SESSION_MINUTES` in rich presence counts the session too.

## 1.0.3 - 2026-11-22

### Fixed
- A player's call is sent only with that player's token. Before, a call refused as expired while the player changed (a sign-in in another tab, a switch of accounts) could be sent again with the new player's token, and a queued save, stat, event or bug report could go out under whoever was signed in when it was sent. Now each call carries the player it was made for, and when the token in hand is another player's nothing is sent (`context_changed`); the work waits for its own player.
- Moving waiting progress to another account (the first sign-in after playing without one, a merge) adds nothing twice when it is cut short (the app closed between its two writes) and run again. The events queue move is safe the same way.
- One waiting save per slot: a newer save takes the place of an older one not sent yet (the older one's call ends with `save_replaced`), and the saves of a slot go in the order they were made, so an older copy never lands after a newer one. Before, every save made offline waited on its own and they went in no set order.

## 1.0.2 - 2026-11-15

### Fixed
- The plugin did not compile on Unreal Engine 5.6 and later: the language lookup used an engine type without its header, and the in-engine tests used an automation flag those versions no longer have.
- A game's own module could not call the C++ API (`krtu::Client`, the types, the validator): the plugin did not export it, so modular builds (the editor on every platform) failed to link. The whole public C++ API is exported now.

## 1.0.1 - 2026-11-15

### Changed
- No change in this package: the SDK packages share one version, and 1.0.1 fixes the Unity package.

## 1.0.0 - 2026-11-15

First release. Unreal Engine 5.3 or later.

### Added
- The Krtuworks game instance subsystem, started with the game from `krtuworks-config.json` next to the `.uproject`; TEST in development builds, LIVE in Shipping builds; the app's type.
- Blueprint nodes for sign-in, saves, progress, sending, remote config, bug reports and the validator, and a C++ core with no dependencies.
- Guests with a device key, Krtuworks ID sign-in on desktops (system browser, loopback return), phones (iOS ASWebAuthenticationSession, Android browser and the app's scheme) and consoles (a code to enter at id.krtuworks.com/link).
- Secrets in the platform's secure storage: Windows DPAPI, macOS Keychain, iOS Keychain (this device only), Android Keystore with a no-backup folder, Linux and Steam Deck sealed to the machine.
- Steam (the KrtuworksSteam plugin): the Steam account's player, each session's licence check, achievements both ways with the Steam accounts the player allowed: the session's Steam account (`platformLink`), `OnPlatformLinkNotice` for a second account waiting for the player's answer (`answerPlatformConsent` Call operation), a third one or another Krtuworks ID's.
- Steam Cloud mirrors the slots the console marks for it (the platform services' `cloud()`; SAVE, PROFILE and SETTINGS, never DEVICE_SETTINGS): the server is the record and Steam holds each slot's current version as `krtuworks-<slot>.bin`; whichever side moved alone goes to the other; SETTINGS take the latest; a copy nothing can order waits for the player (`OnPlatformSaveConflict`, then the `resolveFile` Call operation); a slot Steam has no room for is left alone. The `syncPlatformFiles` Call operation lines them up on demand. Only with the session's Steam account allowed and Steam Cloud on.
- Steam stats mirror the server (the platform services' stat calls): stats with a Steam API name get the server's value, never an increase; the launch's sync imports the player's existing Steam values where the stat's kind allows; values are stored on Steam at most every 2 minutes and on pause or exit. Only with the session's Steam account allowed; achievements unlock on Steam only then too.
- Leaderboards (the `leaderboards` module): the `SubmitScore` node (C++ `SubmitScore`, `Call` operation `submitScore`) keeps a score on the device until the server has it, like a stat (same durable queue, one id per op, a lost answer is sent again unchanged); waiting scores of a board fold by its rule (KEEP_BEST the better, FORCE_UPDATE the last); a score the server refuses for good is dropped, and one sent while the module is off waits. `GetLeaderboards` (the player's own score, details and rank) and `GetLeaderboardEntries` (global or around the player) show Krtuworks usernames. On Steam, a board that takes the platform's row in is read once per board and Steam account (the player's own row only, with the session's Steam account allowed) and sent as a score from the platform; the SDK never writes a score to Steam, the server does.
- Steam rich presence (the `presence` module, games only): the app declares its states on the console and the game says which one is true (`SetPresence` node with a state key and its params, `Call` operation `setPresence`). When nothing is shown the answer is not a failure: `applied` is false with a `reason` (no_platform, not_game, module_disabled, hidden, unknown_state, param_missing, states_unknown or platform_rejected). LEVEL and SESSION_MINUTES fill themselves, `ClearPresence` and `SetPresenceGroup` (Steam's party display) are on the subsystem, and the player's own switch is the `SetPresenceVisible` and `PresenceVisible` nodes (off clears Steam at once and remembers the state).
- DLC ownership (games only): C++ `ownsDlc(key)`, `entitlements()` and `refreshEntitlements()` (`Call` operations `ownsDlc {key}`, `entitlements`, `refreshEntitlements`). The server's answer for this launch comes first (its check of the session's Steam ticket); when the server could not check, the Steam client's own answer (the platform services' `ownership()`); without that, the last server answer kept on the device per player and environment.
- Sessions, events, levels and deaths for games, stats and achievements kept on the device until the server has them, cloud saves with conflict handling, remote config, modules, A/B tests, player profile card.
- Bug reports with a screenshot (`CaptureScreenshot`) and the "fixed" notice; profile picture reports.
- A guest's account deletion, its cancellation and data copy from inside the game.
- The validator (`Validate`) for the release report.
