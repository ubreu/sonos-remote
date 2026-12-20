# Multi-Device Firmware Structure Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** One PlatformIO project builds firmware for the StickS3 (unchanged) and the StopWatch (status screen only).

**Architecture:** `src/common/` holds `main.cpp`, `Network`, `Config`; each `src/devices/<name>/` holds its own `Ui` class with the same constructor, `begin()` and `update()`. Each PlatformIO env compiles `common/` plus exactly one device folder via `build_src_filter`.

**Tech Stack:** PlatformIO (espressif32@6.12.0, Arduino), M5Unified/M5GFX 0.3.1, C++17.

**Spec:** `docs/superpowers/specs/2026-12-20-multi-device-structure-design.md`

## Global Constraints

- StickS3 behaviour is unchanged: `src/Ui.cpp`, `src/Ui.h`, `src/Network.*`, `src/Config.h`, `src/main.cpp` move with `git mv` and receive no content edits.
- No device `#ifdef`s in `src/common/`.
- M5GFX and M5Unified stay pinned at `0.3.1`; no additional libraries.
- Only `sticks3` and `stopwatch` envs and folders; nothing for Dial or CoreS3.
- `default_envs = sticks3`.
- No `Co-Authored-By` or other attribution trailers in commit messages.
- Work on branch `multi-device-structure`, not `main`.
- There is no on-device test harness. Firmware tasks are verified by a successful build; hardware behaviour is checked by the owner.

## Review Focus

None of these can be pinned by an automated test in this repo; they are the owner's hardware checks and the reviewer's reading checks.

- StopWatch boots with the pinned libraries: display lights up and the status screen is visible (M5Unified auto-detects the board; nothing in our code selects it).
- StopWatch status text sits inside the round display: both lines centred, nothing drawn in the corners.
- Long status messages (for example "Speaker unavailable") stay within the visible circle at the chosen font.
- `main.cpp`'s "Network task failed" message is drawn at (5, 20), which is outside the visible circle on the StopWatch. It is left as is because shared code must not change StickS3 output; it is not logged to serial either, so on the StopWatch this failure would be invisible. Carry it into the touch-UI work.
- StickS3 after the move: same screens, same button behaviour, same dimming at 10 s and blanking at 30 s.

---

### Task 1: Move sources into `common/` and `devices/sticks3/`

**Files:**
- Move: `src/main.cpp`, `src/Network.cpp`, `src/Network.h`, `src/Config.h` → `src/common/`
- Move: `src/Ui.cpp`, `src/Ui.h` → `src/devices/sticks3/`
- Modify: `platformio.ini`

**Interfaces:**
- Produces: a shared `[env]` section in `platformio.ini` that Task 2's env inherits; the device contract — a device folder provides `Ui.h` declaring `class Ui` with `explicit Ui(Network&)`, `void begin()`, `void update()`.

- [ ] **Step 1: Create the branch**

```bash
git switch -c multi-device-structure
```

- [ ] **Step 2: Record the baseline build**

Run: `pio run -e sticks3`
Expected: `SUCCESS`. Note the reported Flash and RAM sizes.

- [ ] **Step 3: Move the files**

```bash
mkdir -p src/common src/devices/sticks3
git mv src/main.cpp src/Network.cpp src/Network.h src/Config.h src/common/
git mv src/Ui.cpp src/Ui.h src/devices/sticks3/
```

- [ ] **Step 4: Replace `platformio.ini`**

```ini
[platformio]
default_envs = sticks3

[env]
platform = espressif32@6.12.0
board = esp32-s3-devkitc-1
framework = arduino
board_build.arduino.memory_type = qio_opi
board_build.flash_mode = qio
monitor_speed = 115200
build_unflags = -std=gnu++11
build_flags =
    -std=gnu++17
    -DESP32S3
    -DBOARD_HAS_PSRAM
    -mfix-esp32-psram-cache-issue
    -DARDUINO_USB_CDC_ON_BOOT=1
    -DARDUINO_USB_MODE=1
    -Isrc/common
lib_deps =
    https://github.com/m5stack/M5GFX.git#0.3.1
    https://github.com/m5stack/M5Unified.git#0.3.1

[env:sticks3]
board_upload.flash_size = 8MB
board_build.arduino.partitions = default_8MB.csv
build_src_filter = +<common/> +<devices/sticks3/>
build_flags =
    ${env.build_flags}
    -Isrc/devices/sticks3
```

- [ ] **Step 5: Verify the build and the host tests**

Run: `pio run -e sticks3`
Expected: `SUCCESS`, Flash and RAM sizes equal to the baseline from Step 2.

Run: `./tests/run.sh`
Expected: exits 0.

Run: `git diff --cached -M --stat`
Expected: the six source files appear as pure renames (no content changes).

- [ ] **Step 6: Commit**

```bash
git add -A src platformio.ini
git commit -m "Split sources into common and per-device folders"
```

---

### Task 2: StopWatch env with a status screen

**Files:**
- Create: `src/devices/stopwatch/Ui.h`
- Create: `src/devices/stopwatch/Ui.cpp`
- Modify: `platformio.ini` (append env)

**Interfaces:**
- Consumes: `[env]` from Task 1; `Network::readIfNew(Snapshot&)`, `Snapshot::message`, `Snapshot::revision` from `src/common/Network.h`.
- Produces: `class Ui` satisfying the device contract from Task 1.

- [ ] **Step 1: Append the env to `platformio.ini`**

```ini

[env:stopwatch]
board_upload.flash_size = 16MB
board_build.arduino.partitions = default_16MB.csv
build_src_filter = +<common/> +<devices/stopwatch/>
build_flags =
    ${env.build_flags}
    -Isrc/devices/stopwatch
```

- [ ] **Step 2: Verify the build fails for the expected reason**

Run: `pio run -e stopwatch`
Expected: FAIL with `Ui.h: No such file or directory`.

- [ ] **Step 3: Write `src/devices/stopwatch/Ui.h`**

```cpp
#pragma once
#include "Network.h"
#include <M5Unified.h>
class Ui {
    Network& network;
    Snapshot latest;
    uint32_t lastRevision = UINT32_MAX;
    void render();

  public:
    explicit Ui(Network& n) : network(n) {}
    void begin();
    void update();
};
```

- [ ] **Step 4: Write `src/devices/stopwatch/Ui.cpp`**

- `begin()`: set brightness to 150 and call `render()`.
- `update()`: call `M5.update()`, then `network.readIfNew(latest)`; if `latest.revision != lastRevision`, store it and call `render()`.
- `render()`: draw directly to `M5.Display` (no sprite). Fill the screen `TFT_BLACK`. With text datum `middle_center` and `cx = width()/2`, `cy = height()/2`:
  - `"Sonos Remote"` at `(cx, cy - 30)`, font `&fonts::FreeSansBold18pt7b`, `TFT_WHITE`.
  - `remote::displayText(latest.message)` (from `<Text.h>`) at `(cx, cy + 20)`, font `&fonts::FreeSans12pt7b`, colour `0x9cf3`.
- No input handling, no dimming.

- [ ] **Step 5: Verify both envs build**

Run: `pio run -e sticks3 -e stopwatch`
Expected: `SUCCESS` for both; the `stopwatch` summary reports a 16 MB flash layout.

- [ ] **Step 6: Commit**

```bash
git add platformio.ini src/devices/stopwatch
git commit -m "Add StopWatch env with status screen"
```

---

### Task 3: CI and README

**Files:**
- Modify: `.github/workflows/ci.yml` (last line)
- Modify: `README.md` (build commands near lines 11-12 and 26-27, "Project layout" block, the CI sentence in "Tests")

- [ ] **Step 1: Build both envs in CI**

In `.github/workflows/ci.yml` change `pio run -e sticks3` to `pio run -e sticks3 -e stopwatch`.

- [ ] **Step 2: Update the README**

- Intro/build section: state that two devices are supported — StickS3 (`sticks3`, full button UI) and StopWatch (`stopwatch`, status screen only for now) — and that `-e <env>` selects the device in the build and upload commands. Keep the existing `sticks3` commands as the example.
- Replace the `src/` part of the "Project layout" block with:

```text
src/
  common/
    main.cpp                    hardware startup
    Config.h                    compile-time config fallback
    Network.h/.cpp              FreeRTOS task, Wi-Fi, SSDP, HTTP, NVS
  devices/
    sticks3/Ui.h/.cpp           M5GFX rendering, buttons, inactivity
    stopwatch/Ui.h/.cpp         status screen (touch UI to follow)
```

- Below that block add one sentence: each device folder provides a `Ui` class with `Ui(Network&)`, `begin()` and `update()`, and each PlatformIO env compiles `common/` plus one device folder.
- In "Tests", change "CI also runs `pio run -e sticks3`" to name both envs.
- Leave the button table, power-management and other StickS3-specific text unchanged, but make sure its heading or lead-in says it describes the StickS3.

- [ ] **Step 3: Verify**

Run: `grep -n "sticks3\|stopwatch" README.md .github/workflows/ci.yml`
Expected: both env names appear in each file.

Run: `./tests/run.sh && pio run -e sticks3 -e stopwatch`
Expected: tests exit 0, both builds `SUCCESS`.

- [ ] **Step 4: Commit**

```bash
git add README.md .github/workflows/ci.yml
git commit -m "Build both devices in CI and document the layout"
```
