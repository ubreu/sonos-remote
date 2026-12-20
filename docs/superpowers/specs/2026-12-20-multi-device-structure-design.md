# Multi-device firmware structure

## Intent

The remote runs on the M5Stack StickS3 only. We are adding the M5Stack StopWatch
(ESP32-S3R8, 16 MB flash, 1.75" round 466×466 AMOLED with touch, two buttons),
which will get a touch-first interface of its own. This change restructures the
project so one repository builds firmware for both devices. The StopWatch touch
UI itself is a separate, later design.

## Goals

- One PlatformIO project with one env per device: `sticks3`, `stopwatch`.
- Everything up to and including `Network` is shared; each device owns its UI.
- StickS3 behaviour is unchanged.
- The `stopwatch` env builds, boots, and shows the connection status, proving
  the board, display and shared network code work together.
- CI builds both envs.

## Non-goals

- The StopWatch touch UI (screens, gestures, haptics, audio).
- Folders or envs for devices we are not building yet (Dial, CoreS3).
- A shared UI abstraction. Code moves to `common/` only once two UIs
  actually repeat it.

## Anti-goals

- Any visible change on the StickS3.
- Device `#ifdef`s inside shared code.

## Approaches

- **A: One UI per device, picked at build time (chosen).** Each device folder
  holds its own `Ui` class with the same `begin()` / `update()` methods; each
  env compiles only its folder. StickS3 code moves unchanged. Some duplication
  between UIs may appear later.
- **B: Shared app logic, per-device view.** Shares more, but the abstraction
  would be shaped by the button UI before the touch UI exists and would likely
  not fit it.
- **C: Separate firmware projects sharing `lib/RemoteCore`.** Duplicates
  `Network` and build config for no gain at two devices.

A was picked because the two UIs share nothing above `Network`.

## Design

```
lib/RemoteCore/            unchanged
lib/TinyXML2/              unchanged
src/
  common/
    main.cpp               moved from src/
    Network.cpp/.h         moved from src/
    Config.h               moved from src/
  devices/
    sticks3/Ui.cpp/.h      moved from src/, unchanged
    stopwatch/Ui.cpp/.h    new, status screen only
platformio.ini
```

- **Device contract:** each device folder provides `Ui.h` declaring
  `class Ui` with `explicit Ui(Network&)`, `void begin()`, `void update()`.
  `main.cpp` includes `"Ui.h"` and knows nothing else about the device.
- **Build selection:** a shared `[env]` section holds platform, framework,
  common flags and `lib_deps`. Each device env adds
  `build_src_filter = +<common/> +<devices/NAME/>` and
  `-Isrc/common -Isrc/devices/NAME`, plus its flash size and partition table.
- **`stopwatch` env:** 16 MB flash, `default_16MB.csv`, `qio_opi` memory.
  M5GFX/M5Unified stay at 0.3.1, which already supports the board; no extra
  libraries.
- **StopWatch placeholder UI:** draws the app name and `Snapshot::message`
  (Wi-Fi / discovery status), centred for the round display, redrawn when the
  snapshot revision changes. No input handling.
- **`default_envs`** stays `sticks3`.
- **CI:** the firmware job runs `pio run -e sticks3 -e stopwatch`.
- **README:** layout section and build commands updated for both envs.

## Calls made by the author (not decided in conversation)

- The placeholder status screen for the StopWatch, so the new env has
  something to compile and verify on hardware.
- `board = esp32-s3-devkitc-1` for the StopWatch, matching the StickS3 env,
  rather than `esp32s3box` from M5Stack's example.
- `default_envs` stays `sticks3`.

## Verification

- `./tests/run.sh` passes.
- `pio run -e sticks3` and `pio run -e stopwatch` both build.
- On hardware: StickS3 behaves as before; StopWatch shows the status screen
  and reaches a connected state. Hardware checks are done by the owner.

## Left to the builder

- Exact wording and font of the placeholder screen.
- Whether `git mv` is one commit or split from the build changes.
