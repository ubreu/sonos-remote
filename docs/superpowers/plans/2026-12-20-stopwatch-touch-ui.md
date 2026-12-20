# StopWatch Touch UI Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Give the M5Stack StopWatch a three-screen touch remote (Player, Volume, Speakers) plus a session picker, controlling Sonos sessions (groups) rather than single speakers.

**Architecture:** Everything that can be decided without hardware lives in `lib/RemoteCore` as pure, host-tested C++: session derivation, group volume and join/leave requests, the gesture recognizer and the volume stepper. `src/common/Network` gains a sessions mode that only the StopWatch turns on. `src/devices/stopwatch/` draws with M5GFX into a full-screen sprite and feeds raw touch samples into the recognizer.

**Tech Stack:** PlatformIO (espressif32@6.12.0, Arduino), M5Unified/M5GFX 0.3.1, C++17, host tests via `tests/run.sh`.

**Spec:** `docs/superpowers/specs/2026-12-20-stopwatch-touch-ui-design.md`

## Global Constraints

- M5GFX and M5Unified stay at `0.3.1`. No new libraries.
- No device `#ifdef`s in `src/common/` or `lib/`.
- StickS3: no visible change and no change in network traffic. `src/devices/sticks3/` is not edited. With sessions mode off, `Network` sends exactly the requests it sends today.
- The UI never performs HTTP. All Sonos traffic stays in the network worker.
- A swipe between screens never triggers a control.
- The last speaker of a session cannot be removed, in the UI and in the worker.
- Join is a single request; no coordinator hand-over step.
- Volume on the StopWatch: 1 per tap; hold repeats 1 per 100 ms after 400 ms; merged into at most one request per 250 ms. StickS3 keeps its step of 3.
- Screen power: brightness 150, dim to 30 after 10 000 ms without input, off after 30 000 ms; the first touch or press only wakes.
- Redraw only on input, a snapshot revision change, or a notice expiring.
- Western European accented letters must render in titles and room names.
- No `Co-Authored-By` or other attribution trailers in commit messages.
- Work on branch `stopwatch-touch-ui`, not `main`.
- Host tests: `./tests/run.sh` (single `main()` in `tests/test_core.cpp` using the `CHECK` macro and the `Fake` transport; append new checks before the final summary line). A missing symbol shows as a compile error; that is the "failing test" state.
- Firmware build: `pio run -e sticks3 -e stopwatch`. There is no on-device test harness; hardware behaviour is checked by the owner.

## Review Focus

1. **A touch that starts on a button and drifts off it, or a swipe that starts on a button.** Expected: nothing is triggered. Pinned in Task 3.
2. **A poll result arriving while the owner is holding − / +.** Expected: the number keeps moving in the direction held and does not jump back to the stale polled value. Pinned in Task 4.
3. **A session whose coordinator is not among the visible rooms** (hidden or filtered player). Expected: the session still gets a name and can be selected. Pinned in Task 1.
4. **Titles that are empty, very long, or contain multi-byte or malformed UTF-8** (radio streams, non-Latin scripts). Expected: no crash, no cut in the middle of a character, text stays inside the circle. Pinned in Task 4 (`utf8Prefix`); circle fit is a hardware check in Task 6.
5. **The room list changing under the Speakers screen** (a speaker drops off the network while the list is scrolled or a row is pending). Expected: scroll offset is clamped, the pending mark clears, no out-of-range access. Reading check in Task 10, with the clamp pinned by a test there.

---

## File Structure

```
lib/RemoteCore/src/
  Sonos.h/.cpp        + Session, deriveSessions, sessionOf, planLeave,
                        Sonos::groupVolume/adjustGroupVolume/join/leave/transport
  Gesture.h/.cpp      new: GestureRecognizer (tap, swipe, vertical drag, hold-repeat)
  Volume.h/.cpp       new: VolumeStepper (optimistic value, merged pending delta)
  Text.h/.cpp         + utf8Prefix
src/common/
  Network.h/.cpp      + sessions mode, VolumeBy/Join/Leave commands, sessions in Snapshot
  main.cpp            + one Serial line on network task failure
src/devices/stopwatch/
  Ui.h/.cpp           state, input dispatch, navigation, power, notices
  Layout.h            geometry constants and hit tests for the 466×466 circle
  Draw.h/.cpp         one draw function per screen, fonts, text fitting
tests/test_core.cpp   new checks appended
README.md
```

---

## Stage 1: Player and Volume

### Task 1: Sessions derived from the topology

**Files:**
- Modify: `lib/RemoteCore/src/Sonos.h`, `lib/RemoteCore/src/Sonos.cpp`
- Test: `tests/test_core.cpp`
- Also in this task's first commit: the spec, this plan, and the `.gitignore` line for `.superpowers/`.

**Interfaces:**
- Produces:
  ```cpp
  struct Session {
      std::string coordinatorId, coordinatorIp, name;
      std::vector<std::string> roomIds; // sorted by room name
      bool playing = false;
      std::string title;
  };
  std::vector<Session> deriveSessions(const std::vector<Room>& rooms); // sorted by name
  int sessionOf(const std::vector<Session>& sessions, const std::string& roomId); // -1 if none
  ```
  `name` is the coordinator's room name, or the first member's name if the coordinator is not in `rooms`; with more than one member it is followed by `" + N"` where N is the member count minus one.

- [ ] **Step 1: Create the branch and commit the documents**

```bash
git switch -c stopwatch-touch-ui
git add .gitignore docs/superpowers/specs/2026-12-20-stopwatch-touch-ui-design.md docs/superpowers/plans/2026-12-20-stopwatch-touch-ui.md
git commit -m "Add StopWatch touch UI design and plan"
```

- [ ] **Step 2: Write the failing test**

```cpp
{
    std::vector<Room> r = {
        {"B", "Bedroom", "10.0.0.2", "B", "10.0.0.2"},
        {"K", "Kitchen", "10.0.0.1", "K", "10.0.0.1"},
        {"L", "Living room", "10.0.0.3", "K", "10.0.0.1"},
        {"O", "Office", "10.0.0.4", "HIDDEN", "10.0.0.9"},
    };
    auto s = deriveSessions(r);
    CHECK(s.size() == 3);
    CHECK(s[0].name == "Bedroom" && s[0].roomIds == std::vector<std::string>{"B"});
    CHECK(s[1].name == "Kitchen + 1" && s[1].coordinatorIp == "10.0.0.1");
    CHECK((s[1].roomIds == std::vector<std::string>{"K", "L"}));
    CHECK(s[2].name == "Office" && s[2].coordinatorId == "HIDDEN");
    CHECK(sessionOf(s, "L") == 1);
    CHECK(sessionOf(s, "nope") == -1);
    CHECK(deriveSessions({}).empty());
}
```

- [ ] **Step 3: Run `./tests/run.sh`.** Expected: compile error, `deriveSessions` not declared.
- [ ] **Step 4: Implement `Session`, `deriveSessions`, `sessionOf` in `Sonos.h/.cpp`.** Group by `coordinatorId`.
- [ ] **Step 5: Run `./tests/run.sh`.** Expected: all checks pass.
- [ ] **Step 6: Commit** `git commit -am "Derive sessions from the Sonos topology"`

### Task 2: Session volume requests

**Files:**
- Modify: `lib/RemoteCore/src/Sonos.h`, `lib/RemoteCore/src/Sonos.cpp`
- Test: `tests/test_core.cpp`

**Interfaces:**
- Produces, on `class Sonos`:
  ```cpp
  bool groupVolume(const Room& room, int& volume);
  bool adjustGroupVolume(const Room& room, int delta, int& volume);
  ```
  Both go to `room.coordinatorIp`, service `GroupRenderingControl`, args `InstanceID=0`. `groupVolume` calls `GetGroupVolume` and reads `CurrentVolume`. `adjustGroupVolume` calls `SnapshotGroupVolume`, then `SetRelativeGroupVolume` with `Adjustment=<delta>` and reads `NewVolume`; `delta == 0` sends nothing and returns `groupVolume`'s result. The existing path rule already yields `/MediaRenderer/GroupRenderingControl/Control`.
- Also add to `struct Playback`: `bool groupVolumeKnown = false; int groupVolume = 0;` (not filled by `Sonos::poll`).

- [ ] **Step 1: Write the failing test**

```cpp
{
    Fake f;
    Sonos so(f);
    Room member{"L", "Living room", "10.0.0.3", "K", "10.0.0.1"};
    int v = -1;
    f.add("GetGroupVolume", "<CurrentVolume>40</CurrentVolume>");
    CHECK(so.groupVolume(member, v) && v == 40);
    CHECK(f.calls[0].ip == "10.0.0.1");
    CHECK(f.calls[0].path == "/MediaRenderer/GroupRenderingControl/Control");
    f.clear();
    f.add("SnapshotGroupVolume");
    f.add("SetRelativeGroupVolume", "<NewVolume>37</NewVolume>");
    CHECK(so.adjustGroupVolume(member, -3, v) && v == 37);
    CHECK(f.calls.size() == 2 && f.calls[1].ip == "10.0.0.1");
    CHECK(f.calls[1].body.find("<Adjustment>-3</Adjustment>") != std::string::npos);
    f.clear();
    f.add("GetGroupVolume", "<CurrentVolume>abc</CurrentVolume>");
    CHECK(!so.groupVolume(member, v));
    f.clear();
    f.responses.push_back({500, ""});
    CHECK(!so.adjustGroupVolume(member, 1, v) && !so.error.empty());
    f.clear();
}
```

- [ ] **Step 2: Run `./tests/run.sh`.** Expected: compile error.
- [ ] **Step 3: Implement both methods and the two `Playback` fields.**
- [ ] **Step 4: Run `./tests/run.sh`.** Expected: pass.
- [ ] **Step 5: Commit** `git commit -am "Add Sonos session volume requests"`

### Task 3: Gesture recognizer

**Files:**
- Create: `lib/RemoteCore/src/Gesture.h`, `lib/RemoteCore/src/Gesture.cpp`
- Test: `tests/test_core.cpp`

**Interfaces:**
- Produces:
  ```cpp
  namespace remote {
  enum class GestureType { None, Press, Tap, SwipeLeft, SwipeRight, DragY, HoldRepeat, Cancel };
  struct Gesture {
      GestureType type = GestureType::None;
      int x = 0, y = 0;  // touch-down point, for every type
      int dy = 0;        // DragY: movement since the previous sample
      bool held = false; // Tap: at least one HoldRepeat was emitted first
  };
  class GestureRecognizer {
    public:
      static constexpr int TAP_SLOP = 24, SWIPE_MIN = 90;
      static constexpr uint32_t HOLD_DELAY = 400, REPEAT_INTERVAL = 100;
      Gesture feed(bool down, int x, int y, uint32_t nowMs); // one sample per UI loop
  };
  }
  ```
- Rules (at most one gesture per `feed`):
  - Touch down → `Press`.
  - Still down, never moved more than `TAP_SLOP` from the down point, and `HOLD_DELAY` elapsed → `HoldRepeat`, then again every `REPEAT_INTERVAL`.
  - Once movement exceeds `TAP_SLOP` the touch is a drag for the rest of its life: no `Tap`, no `HoldRepeat`. If at that moment `|dy| > |dx|` it is a vertical drag and every later sample with movement emits `DragY`.
  - Release, not a drag → `Tap` (`held` set if a `HoldRepeat` was emitted).
  - Release of a non-vertical drag with `|dx| >= SWIPE_MIN` and `|dx| > 2*|dy|` → `SwipeLeft` (finger moved left) or `SwipeRight`.
  - Any other release → `Cancel`.

- [ ] **Step 1: Write the failing test**

```cpp
{
    using GT = GestureType;
    GestureRecognizer g;
    CHECK(g.feed(true, 200, 300, 0).type == GT::Press);
    CHECK(g.feed(true, 205, 302, 20).type == GT::None);
    auto tap = g.feed(false, 205, 302, 40);
    CHECK(tap.type == GT::Tap && tap.x == 200 && tap.y == 300 && !tap.held);
    CHECK(g.feed(false, 0, 0, 60).type == GT::None);
    // Review Focus 1: swipe starting on a control never taps.
    g.feed(true, 233, 300, 100);
    CHECK(g.feed(true, 180, 305, 120).type == GT::None);
    CHECK(g.feed(true, 120, 310, 140).type == GT::None);
    CHECK(g.feed(false, 120, 310, 160).type == GT::SwipeLeft);
    g.feed(true, 100, 300, 200);
    g.feed(true, 220, 300, 220);
    CHECK(g.feed(false, 220, 300, 240).type == GT::SwipeRight);
    // Review Focus 1: drift off a button, even back again, is not a tap.
    g.feed(true, 233, 300, 300);
    g.feed(true, 270, 300, 320);
    g.feed(true, 235, 300, 340);
    CHECK(g.feed(false, 235, 300, 360).type == GT::Cancel);
    // Diagonal drag is not a swipe.
    g.feed(true, 100, 100, 400);
    g.feed(true, 200, 180, 420);
    CHECK(g.feed(false, 200, 180, 440).type == GT::Cancel);
    // Vertical drag scrolls and never swipes or taps.
    g.feed(true, 233, 200, 500);
    auto d = g.feed(true, 235, 240, 520);
    CHECK(d.type == GT::DragY && d.dy == 40);
    CHECK(g.feed(true, 235, 250, 540).dy == 10);
    CHECK(g.feed(false, 235, 250, 560).type == GT::Cancel);
    // Hold-to-repeat.
    g.feed(true, 316, 340, 1000);
    CHECK(g.feed(true, 316, 340, 1399).type == GT::None);
    CHECK(g.feed(true, 316, 340, 1400).type == GT::HoldRepeat);
    CHECK(g.feed(true, 316, 340, 1450).type == GT::None);
    CHECK(g.feed(true, 316, 340, 1500).type == GT::HoldRepeat);
    auto rel = g.feed(false, 316, 340, 1520);
    CHECK(rel.type == GT::Tap && rel.held);
}
```

- [ ] **Step 2: Run `./tests/run.sh`.** Expected: compile error.
- [ ] **Step 3: Implement `GestureRecognizer`.**
- [ ] **Step 4: Run `./tests/run.sh`.** Expected: pass.
- [ ] **Step 5: Commit** `git add lib tests && git commit -m "Add touch gesture recognizer"`

### Task 4: Volume stepper and UTF-8 prefix

**Files:**
- Create: `lib/RemoteCore/src/Volume.h`, `lib/RemoteCore/src/Volume.cpp`
- Modify: `lib/RemoteCore/src/Text.h`, `lib/RemoteCore/src/Text.cpp`
- Test: `tests/test_core.cpp`

**Interfaces:**
- Produces:
  ```cpp
  namespace remote {
  class VolumeStepper {
    public:
      static constexpr uint32_t FLUSH_INTERVAL = 250, SETTLE = 1500;
      void sync(int polled, bool known, uint32_t nowMs); // from each snapshot
      bool step(int delta, uint32_t nowMs);  // false if unknown or already at 0/100
      int takePending(uint32_t nowMs);       // merged delta to send, or 0
      bool known() const;
      int shown() const;                     // optimistic value, 0..100
  };
  // First `count` code points of `utf8`; never splits a character; malformed bytes count as one each.
  std::string utf8Prefix(const std::string& utf8, size_t count);
  size_t utf8Length(const std::string& utf8);
  }
  ```
- `step` changes `shown()` immediately and accumulates the delta. `takePending` returns the accumulated delta and resets it, but only when it is non-zero and at least `FLUSH_INTERVAL` has passed since the previous non-zero return. `sync` is ignored while a delta is pending or within `SETTLE` after the last non-zero `takePending`.

- [ ] **Step 1: Write the failing test**

```cpp
{
    VolumeStepper v;
    CHECK(!v.known() && !v.step(1, 0));
    v.sync(40, true, 0);
    CHECK(v.known() && v.shown() == 40);
    CHECK(v.step(1, 1000) && v.step(1, 1050) && v.shown() == 42);
    CHECK(v.takePending(1050) == 2);
    CHECK(v.step(1, 1100) && v.takePending(1100) == 0); // too soon
    // Review Focus 2: stale poll while holding does not pull the number back.
    v.sync(40, true, 1200);
    CHECK(v.shown() == 43);
    CHECK(v.takePending(1300) == 1);
    v.sync(42, true, 1400); // within SETTLE
    CHECK(v.shown() == 43);
    v.sync(43, true, 2900);
    CHECK(v.shown() == 43);
    v.sync(99, true, 5000);
    CHECK(v.step(1, 5000) && !v.step(1, 5010) && v.shown() == 100);
    CHECK(v.takePending(5300) == 1);
    v.sync(0, true, 9000);
    CHECK(!v.step(-1, 9000) && v.takePending(9300) == 0);
    v.sync(0, false, 12000);
    CHECK(!v.known());
}
{
    // Review Focus 4.
    CHECK(utf8Prefix("Beyonc\xC3\xA9 live", 7) == "Beyonc\xC3\xA9");
    CHECK(utf8Prefix("\xE6\x97\xA5\xE6\x9C\xAC", 1) == "\xE6\x97\xA5");
    CHECK(utf8Prefix("abc", 10) == "abc" && utf8Prefix("", 3).empty());
    CHECK(utf8Prefix("a\xC3", 5) == "a\xC3");   // truncated sequence kept as one unit
    CHECK(utf8Prefix("\xFF\xFFz", 2) == "\xFF\xFF");
    CHECK(utf8Length("Beyonc\xC3\xA9") == 7 && utf8Length("\xFF\xFFz") == 3);
}
```

- [ ] **Step 2: Run `./tests/run.sh`.** Expected: compile error.
- [ ] **Step 3: Implement `VolumeStepper`, `utf8Prefix`, `utf8Length`.**
- [ ] **Step 4: Run `./tests/run.sh`.** Expected: pass.
- [ ] **Step 5: Commit** `git add lib tests && git commit -m "Add volume stepper and UTF-8 prefix helper"`

### Task 5: Sessions mode in the network worker

**Files:**
- Modify: `src/common/Network.h`, `src/common/Network.cpp`, `src/common/main.cpp`

**Interfaces:**
- Consumes: `deriveSessions`, `sessionOf`, `Sonos::groupVolume`, `Sonos::adjustGroupVolume`, `Playback::groupVolume*`.
- Produces:
  ```cpp
  enum class CommandType { Select, Refresh, Toggle, Next, Previous, Up, Down, VolumeBy, Join, Leave };
  struct Command { CommandType type; uint32_t created; char room[128]; char session[128]; int8_t delta; };
  struct Snapshot { /* existing fields */ std::vector<remote::Session> sessions; };
  class Network {
    public:
      void setSessions(bool on); // call before start(); default off
      bool submit(CommandType type, const std::string& room = {}, int delta = 0,
                  const std::string& session = {});
  };
  ```
  `Join` and `Leave` are declared here and implemented in Task 9; until then the worker drops them.

**Behaviour with sessions mode on** (off: nothing below runs):
- After every successful topology refresh, `s.sessions = deriveSessions(s.rooms)`, carrying `playing` and `title` over from the previous list by `coordinatorId`.
- After each `sonos.poll` of the selected room, call `groupVolume` and fill `playback.groupVolumeKnown/groupVolume`; copy `playback.playing` and `playback.title` into the selected room's session entry.
- `VolumeBy` (guarded like `Up`/`Down`: `s.available && s.selected == c.room`): `adjustGroupVolume(room, c.delta, v)`; on success store `v` in `playback.groupVolume`; on failure set `s.message = sonos.error`.
- `submit` clamps `delta` to −100..100.

- [ ] **Step 1: Implement the header and worker changes above.**
- [ ] **Step 2: In `main.cpp`, add `Serial.println("Network task failed");` next to the existing on-screen message** (it is drawn outside the StopWatch's visible circle; the on-screen call stays as is for the StickS3).
- [ ] **Step 3: Check the StickS3 path by reading.** With `setSessions` never called, confirm no new `sonos.` call is reachable and `Snapshot::sessions` stays empty.
- [ ] **Step 4: Run `./tests/run.sh` and `pio run -e sticks3 -e stopwatch`.** Expected: tests pass, both envs build.
- [ ] **Step 5: Commit** `git commit -am "Add sessions mode and session volume to the network worker"`

### Task 6: StopWatch UI shell and Player screen

**Files:**
- Create: `src/devices/stopwatch/Layout.h`, `src/devices/stopwatch/Draw.h`, `src/devices/stopwatch/Draw.cpp`
- Modify (rewrite): `src/devices/stopwatch/Ui.h`, `src/devices/stopwatch/Ui.cpp`

**Interfaces:**
- Consumes: `GestureRecognizer`, `Snapshot::sessions`, `sessionOf`, `utf8Prefix`, `utf8Length`, `Network::setSessions`, `Network::submit`, `Network::setIdle`.
- Produces:
  ```cpp
  // Layout.h — all coordinates on the 466×466 display, centre (233, 233).
  namespace layout {
  constexpr int CX = 233, CY = 233, R = 233;
  constexpr int NAME_Y = 92, TITLE_Y = 158, ARTIST_Y = 198, DOTS_Y = 430;
  constexpr int PLAY_X = 233, PREV_X = 100, NEXT_X = 366, TRANSPORT_Y = 300;
  constexpr int PLAY_R = 60, HIT_R = 62; // HIT_R: tap radius for every round button
  constexpr int MINUS_X = 150, PLUS_X = 316, STEP_Y = 340, STEP_R = 38;
  constexpr int RING_R = 215, RING_W = 22; // 270° arc, open at the bottom
  constexpr int ROW_Y0 = 108, ROW_H = 60, ROW_PITCH = 70, ROWS_VISIBLE = 4;
  bool inCircle(int x, int y, int cx, int cy, int r);
  int chordHalfWidth(int y); // usable half-width of the circle at row y, minus a 12 px margin
  }
  enum class Screen { Player, Volume, Speakers };
  // Draw.h
  struct View { Screen screen; bool pickerOpen; std::string notice; int volumeShown; bool volumeKnown;
                int scroll; std::string pendingRoom; int pressedX, pressedY; bool pressed; };
  void drawInit();                                         // font selection, see below
  template <typename D> void drawScreen(D& d, const Snapshot& s, const View& v);
  ```
  `Ui` keeps the public contract `explicit Ui(Network&)`, `begin()`, `update()`.

**Decisions:**
- **Rendering:** `M5Canvas` sprite 466×466, 16-bit, `setPsram(true)` before `createSprite`; if creation fails draw straight to `M5.Display`. Colours: background `0x0000`; the StickS3's `COLOR_PANEL 0x1906`, `COLOR_MUTED 0x9cf3`, `COLOR_ACCENT 0x6e9c`, `COLOR_WARN 0xfca0`.
- **Fonts:** `drawInit` picks the first font that has glyphs for `é ü ñ ø ß` (`IFont::updateFontMetric` returns whether the code point exists; confirm in `lgfx/v1/lgfx_fonts.hpp`). Title candidates: `fonts::lgfxJapanGothicP_40`, then `fonts::efontCN_24` at text size 2. Body (session name, artist, rows) candidates: `fonts::lgfxJapanGothicP_28`, then `fonts::efontCN_24`. Last resort for both: `fonts::Font0` scaled, fed through `remote::displayText` with `cp437_switch` on, as the StickS3 does. Log the choice once on `Serial`. The volume number (Task 7) uses `fonts::Font8` (digits only).
- **Text fitting:** `fit(d, text, maxWidth)` drops code points with `utf8Prefix` and appends `...` until `d.textWidth` fits. `maxWidth` is `2 * layout::chordHalfWidth(y)`.
- **Input:** each `update()` calls `M5.update()`, reads `M5.Touch.getDetail(0)` (`isPressed()`, `x`, `y`) only if `M5.Touch.getCount() > 0`, else feeds `down = false`, and passes the sample to one `GestureRecognizer`.
- **Navigation:** `SwipeLeft` → next screen, `SwipeRight` → previous, no wrap. `M5.BtnB.wasClicked()` cycles Player → Volume → Speakers → Player. `M5.BtnA.wasClicked()` submits `Toggle` for `s.selected` when `s.available`.
- **Power:** identical to `sticks3/Ui.cpp` (`DIM 10000`, `OFF 30000`, brightness 150/30/0, `network.setIdle(screenOff)`). Any touch sample with `down`, or a button press, counts as input. A touch or press that begins while the screen is off is swallowed until its release. Waking from off sets `screen = Screen::Player` and closes the picker.
- **Player:** session name at `NAME_Y` (from `s.sessions[sessionOf(s.sessions, s.selected)].name`, else `"No room"`); title at `TITLE_Y`; artist at `ARTIST_Y`; previous / play-pause / next at `TRANSPORT_Y`. Centre icon is pause when `playback.playing`, else play. If `!s.message.empty()` or `!s.available`, draw the message (or `"No room available"`) in `COLOR_WARN` at `TITLE_Y` in place of title and artist, and the transport buttons in `COLOR_MUTED`. `Tap` inside `HIT_R` of a transport button submits `Previous` / `Toggle` / `Next` for `s.selected`, only when `s.available`. `Press` on a button redraws it highlighted until release.
- **Dots:** three at `DOTS_Y`, 24 px apart, current one white.
- **Notices:** `notice` + `noticeUntil` as on the StickS3; a failed `submit` shows `"Queue full"` for 2000 ms, drawn above the dots.
- `begin()` calls `network.setSessions(true)`, `drawInit()`, sets brightness 150.
- Volume and Speakers screens draw only their name and the dots in this task.

- [ ] **Step 1: Write `Layout.h`.**
- [ ] **Step 2: Write `Draw.h/.cpp` with `drawInit`, `fit`, the Player, the dots and the notice line.**
- [ ] **Step 3: Rewrite `Ui.h/.cpp` with input, navigation, power and notices as decided above.**
- [ ] **Step 4: Run `./tests/run.sh` and `pio run -e sticks3 -e stopwatch`.** Expected: tests pass, both envs build.
- [ ] **Step 5: Commit** `git add src && git commit -m "Add StopWatch touch shell and Player screen"`

### Task 7: Volume screen, read-only Speakers list, README

**Files:**
- Modify: `src/devices/stopwatch/Ui.h`, `Ui.cpp`, `Draw.cpp`, `README.md`

**Interfaces:**
- Consumes: `VolumeStepper`, `CommandType::VolumeBy`, `Playback::groupVolume*`, `View::volumeShown/volumeKnown/scroll`.

**Decisions:**
- **Volume screen:** session name at `y = 150`; number centred at `CY` in `fonts::Font8`; ring per `Layout.h` from 135° to 405° (track `COLOR_PANEL`, fill `COLOR_ACCENT` over `270° * volume / 100`); − and + buttons at `STEP_Y`. Unknown volume: `--` and an empty ring.
- **Stepper wiring:** every `update()` calls `stepper.sync(playback.groupVolume, playback.groupVolumeKnown && s.available, now)`. On the Volume screen, a `Tap` with `held == false` inside `HIT_R` of − / + calls `step(∓1 / ±1)`; each `HoldRepeat` there calls `step` too. Every `update()`: `int d = stepper.takePending(now); if (d) network.submit(CommandType::VolumeBy, s.selected, d);`. A change in `stepper.shown()` marks the screen dirty.
- **Speakers, read-only:** `"Speakers"` title at `y = 82`; rows per `Layout.h`, each as wide as `chordHalfWidth` allows at its `y`; rooms in the current session filled (`0x14343a`-like dark accent) with a filled marker, others `COLOR_PANEL` with an outlined marker. No tap handling and no scrolling yet (first four rooms).
- **README:** device table row for the StopWatch; a "StopWatch controls" section (three screens, swipe, buttons, volume tap/hold, dim/off); note that Speakers is view-only until stage 2.

- [ ] **Step 1: Implement the Volume screen and stepper wiring.**
- [ ] **Step 2: Implement the read-only Speakers list.**
- [ ] **Step 3: Update `README.md`.**
- [ ] **Step 4: Run `./tests/run.sh` and `pio run -e sticks3 -e stopwatch`.** Expected: pass, both build.
- [ ] **Step 5: Commit** `git commit -am "Add StopWatch Volume screen and Speakers list"`

### Stage 1 hardware checkpoint (owner)

Flash with `pio run -e stopwatch -t upload` and check:

- [ ] Serial shows which fonts were chosen; a title with `é` or `ü` renders.
- [ ] Player shows session name, title, artist; long titles end in `...` inside the circle.
- [ ] Play/pause, previous, next work by touch; button A toggles play/pause; button B cycles screens (swap the two in `Ui.cpp` if they feel the wrong way round).
- [ ] Swiping across the transport buttons or − / + changes the screen and triggers nothing.
- [ ] Volume: one tap is one step on all grouped speakers; holding runs smoothly and stops at 0 and 100; the number does not jump back after release.
- [ ] Dims at 10 s, off at 30 s (the AMOLED is fully dark), first touch only wakes and lands on the Player.
- [ ] Unplug Wi-Fi: the message appears on the Player in the warning colour.
- [ ] StickS3 behaves as before.

---

## Stage 2: Speakers and session picker

### Task 8: Join, leave and transport-only poll

**Files:**
- Modify: `lib/RemoteCore/src/Sonos.h`, `lib/RemoteCore/src/Sonos.cpp`
- Test: `tests/test_core.cpp`

**Interfaces:**
- Produces:
  ```cpp
  // False if `leaving` may not leave: it is not in `selected`'s session, or that session has one room.
  // newSelected: `selected`, or if `selected` itself leaves, the first other member by room name.
  bool planLeave(const std::vector<Room>& rooms, const std::string& selected,
                 const std::string& leaving, std::string& newSelected);
  // On class Sonos:
  bool join(const Room& room, const Room& anchor); // room joins anchor's session
  bool leave(const Room& room);
  Playback transport(const std::string& coordinatorIp); // transport state and title only
  ```
  `join`: `AVTransport.SetAVTransportURI` to `room.ip` with `InstanceID=0`, `CurrentURI=x-rincon:<anchor.coordinatorId>`, `CurrentURIMetaData=` (empty). `leave`: `AVTransport.BecomeCoordinatorOfStandaloneGroup` to `room.ip` with `InstanceID=0`. `transport`: `GetTransportInfo` then `GetPositionInfo` on the given IP, filling `transportKnown`, `playing`, `transitioning`, `title`.

- [ ] **Step 1: Write the failing test**

```cpp
{
    std::vector<Room> r = {
        {"B", "Bedroom", "10.0.0.2", "B", "10.0.0.2"},
        {"K", "Kitchen", "10.0.0.1", "K", "10.0.0.1"},
        {"L", "Living room", "10.0.0.3", "K", "10.0.0.1"},
    };
    std::string next;
    CHECK(planLeave(r, "K", "L", next) && next == "K");
    CHECK(planLeave(r, "K", "K", next) && next == "L"); // selected coordinator leaves
    CHECK(planLeave(r, "L", "L", next) && next == "K");
    CHECK(!planLeave(r, "B", "B", next));               // last speaker
    CHECK(!planLeave(r, "K", "B", next));               // not in the session
    CHECK(!planLeave(r, "nope", "K", next));
    Fake f;
    Sonos so(f);
    f.add("SetAVTransportURI");
    CHECK(so.join(r[0], r[2]));
    CHECK(f.calls[0].ip == "10.0.0.2");
    CHECK(f.calls[0].body.find("<CurrentURI>x-rincon:K</CurrentURI>") != std::string::npos);
    CHECK(f.calls[0].body.find("<CurrentURIMetaData></CurrentURIMetaData>") != std::string::npos);
    f.clear();
    f.add("BecomeCoordinatorOfStandaloneGroup");
    CHECK(so.leave(r[2]) && f.calls[0].ip == "10.0.0.3");
    f.clear();
    f.responses.push_back({500, ""});
    CHECK(!so.join(r[0], r[2]) && !so.error.empty());
    f.clear();
    f.add("GetTransportInfo", "<CurrentTransportState>PLAYING</CurrentTransportState>");
    f.add("GetPositionInfo", "<TrackMetaData>&lt;DIDL-Lite&gt;&lt;item&gt;&lt;dc:title "
          "xmlns:dc=\"urn:d\"&gt;Jazz FM&lt;/dc:title&gt;&lt;/item&gt;&lt;/DIDL-Lite&gt;</TrackMetaData>");
    auto p = so.transport("10.0.0.2");
    CHECK(p.playing && p.title == "Jazz FM" && f.calls.size() == 2);
    f.clear();
}
```

- [ ] **Step 2: Run `./tests/run.sh`.** Expected: compile error.
- [ ] **Step 3: Implement the four functions.** If the existing metadata test uses a different DIDL shape, copy that shape into the `GetPositionInfo` fixture.
- [ ] **Step 4: Run `./tests/run.sh`.** Expected: pass.
- [ ] **Step 5: Commit** `git commit -am "Add Sonos join, leave and transport poll"`

### Task 9: Join, leave and other-session polling in the worker

**Files:**
- Modify: `src/common/Network.cpp`

**Interfaces:**
- Consumes: `planLeave`, `Sonos::join`, `Sonos::leave`, `Sonos::transport`, `Command::session`.
- Produces: working `submit(CommandType::Join, roomId, 0, s.selected)` and `submit(CommandType::Leave, roomId, 0, s.selected)`; `Session::playing/title` filled for sessions other than the current one.

**Behaviour (sessions mode only):**
- **Guard:** `Join`/`Leave` are dropped with `s.message = "Room changed"` unless `s.available && s.selected == c.session`. Refresh the topology first if it is older than 5000 ms, as transport commands do.
- **Join:** find the target room and the selected room; if the target is already in the session, do nothing; else `sonos.join(target, selected)`.
- **Leave:** `planLeave(s.rooms, s.selected, c.room, next)`; if false set `s.message = "Last speaker"` and send nothing; else `sonos.leave(target)` and on success set `s.selected = next` and persist it to prefs as `Select` does.
- After either request, successful or not: `refresh(false)` immediately and once more 1500 ms later (Sonos reports the new grouping with a short delay); set `pollDue`.
- **Other sessions:** when not idle and the command queue is empty (`uxQueueMessagesWaiting(queue) == 0`), every 5000 ms poll one session other than the current one, round-robin, with `sonos.transport(coordinatorIp)`; store `playing` and `title`; publish only if either changed. A failed poll sets `playing = false` and clears `title`.

- [ ] **Step 1: Implement the behaviour above.**
- [ ] **Step 2: Re-check the StickS3 path by reading:** none of this runs with sessions mode off.
- [ ] **Step 3: Run `./tests/run.sh` and `pio run -e sticks3 -e stopwatch`.** Expected: pass, both build.
- [ ] **Step 4: Commit** `git commit -am "Handle join, leave and other sessions in the network worker"`

### Task 10: Interactive Speakers screen

**Files:**
- Modify: `lib/RemoteCore/src/Gesture.h`, `lib/RemoteCore/src/Gesture.cpp` (one helper), `src/devices/stopwatch/Ui.h`, `Ui.cpp`, `Draw.cpp`
- Test: `tests/test_core.cpp`

**Interfaces:**
- Produces: `int remote::clampScroll(int offsetPx, int rowCount, int rowsVisible, int rowPitch);` returning an offset in `0 .. max(0, (rowCount - rowsVisible) * rowPitch)`.
- Consumes: `DragY`, `Tap`, `CommandType::Join/Leave`, `View::scroll/pendingRoom`, `Session::playing/title`.

- [ ] **Step 1: Write the failing test** (Review Focus 5)

```cpp
CHECK(clampScroll(-30, 6, 4, 70) == 0);
CHECK(clampScroll(90, 6, 4, 70) == 90);
CHECK(clampScroll(500, 6, 4, 70) == 140);
CHECK(clampScroll(50, 3, 4, 70) == 0);
CHECK(clampScroll(50, 0, 4, 70) == 0);
```

- [ ] **Step 2: Run `./tests/run.sh`.** Expected: compile error.
- [ ] **Step 3: Implement `clampScroll`; run `./tests/run.sh`.** Expected: pass.
- [ ] **Step 4: Implement the screen:**
  - `DragY` on the Speakers screen adds `-dy` to the scroll offset, then `clampScroll`. Re-clamp on every snapshot change. Rows are clipped to the area between the title and the dots.
  - A room outside the current session whose own session has `playing` shows a second line `playing <title>` in `COLOR_WARN` (just `playing` if the title is empty).
  - `Tap` (`held` or not) on a row, hit-tested with the scroll offset applied: ignored while `pendingRoom` is set or `!s.available`. Room outside the session → `submit(Join, room.id, 0, s.selected)`. Room inside → if the session has one room, show notice `"Last speaker stays"` for 2000 ms and send nothing; else `submit(Leave, room.id, 0, s.selected)`. On a successful submit set `pendingRoom` and draw that row in `COLOR_MUTED`.
  - `pendingRoom` clears when that room's membership in the current session differs from what it was at submit time, when `s.message` becomes non-empty, when the room disappears from `s.rooms`, or after 5000 ms.
- [ ] **Step 5: Run `./tests/run.sh` and `pio run -e sticks3 -e stopwatch`.** Expected: pass, both build.
- [ ] **Step 6: Commit** `git add lib src tests && git commit -m "Make the StopWatch Speakers screen interactive"`

### Task 11: Session picker, README

**Files:**
- Modify: `src/devices/stopwatch/Ui.cpp`, `Draw.cpp`, `README.md`

**Interfaces:**
- Consumes: `Snapshot::sessions`, `CommandType::Select`, `View::pickerOpen`.

**Decisions:**
- **Arrow:** drawn right of the session name on the Player when at least one session other than the current one has `playing == true`.
- **Opening:** `Tap` within 30 px vertically of `NAME_Y` and inside the circle, only while the arrow is shown.
- **Contents:** title `"Sessions"` at `y = 92`; rows 84 px high starting at `y = 130`, pitch 100: the current session first (filled), then the other playing sessions by name, at most three rows in total. Each row shows the session name and, below it, its title.
- **Choosing:** `Tap` on another session submits `Select` with its `coordinatorId` if that id is in its `roomIds`, else `roomIds[0]`; then the picker closes. `Tap` on the current session, either swipe, either button, or the screen going off closes it without change. While the picker is open, swipes and buttons do nothing else.
- If the listed sessions change while it is open, redraw; if no other session is playing any more, close it.
- **README:** StopWatch controls section updated for Speakers and the picker; remove "grouping/ungrouping" and "group volume" from the limitations list for the StopWatch; add the observed behaviour of the other rooms when a session's coordinator room is pulled away (owner fills this in after the hardware check); state that the StickS3 keeps single-speaker volume.

- [ ] **Step 1: Implement the arrow, picker drawing and input.**
- [ ] **Step 2: Update `README.md`.**
- [ ] **Step 3: Run `./tests/run.sh` and `pio run -e sticks3 -e stopwatch`.** Expected: pass, both build.
- [ ] **Step 4: Commit** `git commit -am "Add StopWatch session picker"`

### Stage 2 hardware checkpoint (owner)

- [ ] Speakers lists every room; tapping an outside room adds it and it starts playing with the session.
- [ ] Tapping a room in the session removes it; the rest keeps playing.
- [ ] Removing the room that leads the session keeps the music on the remaining speakers, and the watch keeps controlling them.
- [ ] Tapping the only speaker shows "Last speaker stays" and nothing changes.
- [ ] A room playing something else shows `playing <title>`; adding it works.
- [ ] Observe only: pull the leading room of another two-room session into the current one and note what the other room does. Record it in the README.
- [ ] With more than four rooms the list scrolls; scrolling never toggles a speaker.
- [ ] With two sessions playing, the arrow appears; the picker switches sessions and the Player follows.
- [ ] Commands still feel immediate with several sessions present.
- [ ] StickS3 behaves as before.
