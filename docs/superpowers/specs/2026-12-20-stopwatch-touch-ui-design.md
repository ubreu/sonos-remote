# StopWatch touch UI design

## Intent

The M5Stack StopWatch (1.75" round 466×466 AMOLED, touch, two buttons) builds
and boots but only shows a status line. This design gives it a real remote: a
touch-first, multi-screen UI for controlling whatever Sonos session is playing,
including which speakers are part of it. The StickS3 can only control one
speaker at a time through a text menu; the StopWatch should make the common
actions (pause, skip, volume, "also play in the living room") one or two
touches each.

## Terms

- **Room / speaker:** one visible Sonos player, as in `remote::Room`.
- **Session:** a Sonos group: all rooms sharing one coordinator. A room playing
  alone is a one-speaker session.
- **Current session:** the session containing the selected room
  (`Snapshot::selected`). All controls act on it.

## Goals

- **Player screen:** session name, track title, artist, play/pause, previous,
  next.
- **Volume screen:** shows and changes the volume of the whole current session.
- **Speakers screen:** lists all rooms; tapping one adds it to or removes it
  from the current session.
- **Session picker:** when more than one session is playing, lets the owner
  choose which one the watch controls.
- **Screen power:** dim after 10 s without input, off after 30 s; the first
  touch or button press only wakes the screen. Same timings as the StickS3.
- **Hardware buttons:** one toggles play/pause, the other cycles to the next
  screen, so the basics work without looking.
- **Connection problems** (no Wi-Fi, no rooms, speaker unavailable, command
  errors) are visible on the Player.

## Non-goals

- Per-speaker volume, mute, artwork, favourites, seeking, queue browsing.
- Dragging the volume ring.
- Animated screen transitions.
- Changing the StickS3 UI to use sessions or session volume.
- Starting music in a room where nothing is queued.

## Anti-goals

- Any visible or network-traffic change on the StickS3.
- Device `#ifdef`s in shared code.
- The UI talking to speakers directly. All Sonos traffic stays in the network
  worker, as today.
- A swipe between screens triggering a control (volume change, play, speaker
  toggle).
- Removing the last speaker from a session. The watch refuses.

## Approaches

- **A: Draw with M5GFX, extend the shared core (chosen).** The UI is drawn the
  way the StickS3 one is, into an off-screen sprite, with a small touch handler
  for taps and swipes. `RemoteCore` and `Network` gain sessions, session volume
  and join/leave. No new libraries; both devices stay in one style; the StickS3
  could adopt grouping later. Cost: no slide animations, and lists and hit
  testing are hand-written.
- **B: LVGL.** Animated swipes, scrolling lists and better fonts for free, but
  a large new dependency with its own configuration and memory tuning, and two
  devices built in two styles. Too much machinery for three fixed screens.
- **C: Like A, with session logic inside the StopWatch folder.** Less shared
  change now, but the UI would talk to speakers, breaking the existing
  worker/UI split, and the StickS3 could never reuse it.

The owner picked A, built in two stages (see Stages).

## Screens

Mockups: `.superpowers/brainstorm/89941-1797785467/content/flow-v2.html`
(local, not committed). Layout coordinates there are indicative, drawn on a
466×466 circle; colours follow the StickS3 accent/muted/warn roles on a true
black background.

Three screens in a fixed order: **Player, Volume, Speakers**. A horizontal
swipe moves to the neighbouring screen (no wrap-around); the screen button
cycles Player → Volume → Speakers → Player. Three dots at the bottom show the
position. Screens switch instantly. The watch starts on the Player and returns
to it when the screen wakes from off.

### Player

- Top: session name. One speaker: its room name. Several: the coordinator's
  room name plus the count of the others, e.g. `Kitchen + 1`.
- Middle: track title (large) and artist (muted). Text that does not fit is
  clipped with an ellipsis.
- Below: previous, play/pause (large centre button), next. The centre icon
  shows pause while playing and play otherwise.
- When `Snapshot::message` is non-empty or no room is available, the message
  replaces title and artist in the warning colour, and the transport buttons
  are drawn muted. Tapping them does nothing while no room is available.
- When a second session is playing, a small arrow appears next to the session
  name, and tapping the name opens the session picker.

### Volume

- Session name, the session volume as a large number, and a 270° ring showing
  the same level. The ring is display only.
- − and + buttons change the volume by 1 per tap (owner's decision; the
  StickS3 keeps its step of 3). The number updates immediately on tap and is
  corrected by the next poll.
- Holding − or + repeats the step (owner's decision): after a short delay
  the volume keeps changing by 1 at a steady rate, roughly ten per second,
  until release or until 0 or 100 is reached. Holding counts as input, so the
  screen does not dim meanwhile.
- Quick successive taps and held repeats are merged into one request carrying the total
  change, so fast tapping or holding neither fills the command queue nor lags behind.
- Unknown volume shows `--` and an empty ring.

### Speakers

- A vertical list of all rooms, sorted by name. Rooms in the current session
  are filled and marked; the others are outlined.
- A room outside the session whose own session is playing shows a second line,
  `playing <title>`, so adding it is not a surprise.
- Tap a room outside the session: it joins. Whatever it was playing stops.
  If that room was leading a session with other rooms, what happens to those
  rooms is whatever Sonos does by default; the join stays a single request
  with no hand-over step (owner's decision).
- Tap a room in the session: it leaves and becomes a silent one-speaker
  session. If it is the only room in the session, nothing is sent and a short
  notice says so.
- With more rooms than fit (about four), the list scrolls with a vertical
  drag.
- While a join or leave is in flight the tapped row is shown as pending and
  further taps on the list are ignored.

### Session picker

- Opens over the Player. Lists the current session and every other session
  that is playing, each with its name and track title.
- Tapping one selects it and returns to the Player. Tapping the current one,
  swiping, or pressing either button closes the picker without change.

## Input

- **Tap** acts on release, on the control under the touch-down point, and only
  if the finger moved less than a small threshold.
- **Horizontal swipe** changes screen and never triggers a control.
- **Vertical drag** scrolls the Speakers list only.
- **Buttons:** one is play/pause, the other is next screen. Which physical
  button is which is settled on the device.
- While the screen is off, the first touch or press only wakes it (the
  StickS3's "swallow" rule).
- If the command queue is full, a short notice appears, as on the StickS3.

## Shared code changes

All Sonos work stays in `lib/RemoteCore` (pure, host-tested) and
`src/common/Network`.

- **Sessions mode.** `Network` gets a switch the UI sets in `begin()`, before
  `start()`. Off (the default, and the StickS3) means today's behaviour and
  traffic exactly. On enables everything below.
- **Session volume.** In sessions mode the poll reads the group volume from
  the coordinator (`GroupRenderingControl`), and a new command changes it by a
  signed amount (the UI sends ±1 per tap or repeat, merged into at most a few
  requests per second). Relative ratios between speakers are preserved by Sonos.
- **Join / leave.** Two new commands. Join points the room at the current
  session's coordinator (`AVTransport.SetAVTransportURI` with
  `x-rincon:<coordinator UUID>`). Leave is
  `AVTransport.BecomeCoordinatorOfStandaloneGroup` on that room. Topology is
  refreshed right after either so the list updates quickly.
- **Selection survives a leave.** If the room that leaves is the selected one,
  the selection moves to a room that stays in the session first, so the watch
  keeps controlling the music rather than the now-silent speaker. Leave is
  also refused in the worker when the session has one room.
- **Stale-command guard.** Join and leave carry both the target room and the
  session they were issued for, and are dropped if the selection changed in
  between, like existing commands.
- **Other sessions.** In sessions mode the snapshot carries, per session:
  coordinator, whether it is playing, and its track title. Other sessions are
  polled more slowly than the current one and not at all while the screen is
  off. This polling must not noticeably delay a queued command.
- **Selecting a session** reuses the existing `Select` command with a room of
  that session.

## Stages

1. **Player and Volume.** Sprite rendering, touch and swipe handling, buttons,
   dim/off, sessions mode with session volume. The Speakers screen exists as
   a read-only list. Flashable and useful on its own.
2. **Speakers and session picker.** Join/leave, other-session polling, the
   interactive list and the picker.

## Constraints

- M5GFX/M5Unified stay at 0.3.1. No new libraries.
- A full-screen 16-bit sprite is about 434 KB and must live in PSRAM; if it
  cannot be allocated, draw directly to the display as the StickS3 does.
- Western European accented letters must render in titles and room names.
  `remote::displayText` produces CP437 bytes for the built-in bitmap font,
  which is too coarse at this size; the larger font chosen must cover Latin-1.
  The built-in `FreeSans*` and `DejaVu*` fonts are ASCII only, so this points
  to the built-in U8g2 fonts (`efont*` and similar, up to 40 px); their glyph
  coverage still has to be checked.
- Touch and both buttons are supported for this board by the pinned 0.3.1
  libraries (checked in `.pio/libdeps/stopwatch`).
- Redraw only on input, a snapshot revision change, or a notice expiring.

## Calls made by the author (not decided in conversation)

- Swipe navigation without wrap-around, three dots, instant switching, return
  to Player on wake.
- Session name format `Coordinator + N`.
- Message replaces title/artist on the Player.
- The picker lists only playing sessions plus the current one. Consequence:
  with nothing playing anywhere, the way to move the watch to another room is
  the Speakers screen (add it, remove the old one).
- A sessions-mode switch on `Network` rather than always polling group volume,
  to keep StickS3 traffic unchanged.
- Selection moves to a remaining room when the selected room leaves.
- Merged requests and the immediate number update described under Volume;
  the hold delay and repeat rate.
- The StickS3 keeps per-speaker volume (stated to the owner, not objected to).

## Verification

- `./tests/run.sh` passes, with new host tests for: session derivation and
  naming from a topology, group volume request/response, join and leave
  requests, refusing to leave a one-room session, and selection moving on
  leave.
- `pio run -e sticks3 -e stopwatch` builds.
- On hardware, by the owner: each screen and gesture; a swipe never triggers a
  control; session volume moves all grouped speakers; join, leave, and leave
  of the coordinator room keep the music playing on the remaining speakers;
  pulling the coordinator room of another multi-room session (observe only);
  dim/off/wake; the StickS3 behaves as before.

## To confirm against Sonos documentation or hardware while building

- Whether `SnapshotGroupVolume` must precede a relative group volume change.
- That the remaining speakers keep playing when the coordinator room leaves
  via `BecomeCoordinatorOfStandaloneGroup`.
- What the other rooms of a session do when its coordinator room is pulled
  into the current session. Observe and record it in the README; do not
  work around it.
- Button naming (`BtnA`/`BtnB`) and touch flick/drag details in M5Unified for
  this board.

## Left to the builder

- Exact geometry, fonts, colours and thresholds (tap movement, swipe distance).
- Names and shapes of new types, commands and the sessions-mode switch.
- Poll cadence for other sessions, within the constraint above.
- Whether pure UI helpers (hit testing, list layout) move into `RemoteCore`
  for host tests.
- README updates: device table, a StopWatch controls section, limitations.
