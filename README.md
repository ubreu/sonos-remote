# M5Stack Sonos remote

Standalone 2.4 GHz Wi-Fi remote for a local Sonos system. C++17, Arduino ESP32, PlatformIO, M5Unified / M5GFX. No server, cloud token or Home Assistant.

## Supported devices

| Device | PlatformIO env | State |
|---|---|---|
| M5Stack StickS3 | `sticks3` (default) | Full button UI, described below |
| M5Stack StopWatch | `stopwatch` | Touch UI: Player, Volume and Speakers screens, described under StopWatch controls |

Pass `-e <env>` to `pio run` to pick the device. The commands and the Controls and Power management sections below describe the StickS3.

## Quick start (macOS / Linux / Windows)

1. Copy `include/local_config.example.h` to `include/local_config.h`. Fill in your **2.4 GHz** Wi-Fi SSID and password. Escape quotes and backslashes as C++ string literals. If multicast discovery is blocked, provide the IPv4 address of one reachable Sonos player as `REMOTE_SEED_IP`.
2. Connect the StickS3 using a USB-C **data** cable. Build and upload:

   ```sh
   pio run -e sticks3
   pio run -e sticks3 -t upload
   pio device monitor -b 115200
   ```

   Select an explicit serial port if necessary: `pio device list`, then add `--upload-port /dev/cu.usbmodemXXXX` (macOS), `/dev/ttyACM0` (Linux), or `COM5` (Windows). Close the monitor before uploading.
4. If the board is not detected or cannot auto-enter flashing mode, follow M5Stack's StickS3 download procedure: attach USB, hold the **power** button until the green LED blinks, then release. Retry upload. After flashing use the hardware power button to reset if needed.
5. Wait for connection and room discovery; the remote selects the first room alphabetically on the initial successful boot. Hold A to access Rooms.

### Alternative: Nix dev shell

With [Nix](https://nix.dev/install-nix) (flakes enabled) no separate PlatformIO installation is needed. `nix develop` opens a shell with PlatformIO, clang-format and these shortcuts; with [direnv](https://direnv.net/), run `direnv allow` once to load it automatically.

| Command | Runs |
|---|---|
| `build` | `pio run` for both devices; `build stopwatch` builds only that one |
| `upload` | `pio run -e sticks3 -t upload`; `upload stopwatch` flashes the StopWatch |
| `monitor` | `pio device monitor -b 115200` |
| `host-tests` | `./tests/run.sh` |
| `treefmt` | clang-format on the C++ sources, alejandra on the Nix files |

The shell is defined in `nix/devshell.nix` using [nix-shell-parts](https://github.com/ergon/nix-shell-parts).

## Controls

There are two programmable application buttons. A is the front application button, B the side application button; verify orientation on your unit. A hold is at least 600 ms. Actions occur on release.

| Screen | A short | A hold | B short | B hold |
|---|---|---|---|---|
| Now playing | Play/pause | Menu | Volume +3 | Volume -3 |
| Menu | Next option | Back | Select option | No action |
| Rooms | Next room | Back | Select room | No action |

The menu provides Rooms, Next track, Previous track, Refresh rooms and Back. A room list scrolls as you move through it; the asterisk denotes the active room.
The power button remains hardware-controlled: single click powers on/resets, double click powers off. Do not use it as an application button.

The remote shows selected room, playing/paused/unknown state, available track/artist/album metadata and selected-room volume. The display dims after 10 seconds, blanks after 30 seconds. The first press after blanking wakes the screen only; the following press executes the action.

## StopWatch controls

The StopWatch controls a Sonos *session*: the selected room together with every room grouped with it. It has three screens. Swipe left or right to move between them; the dots at the bottom show where you are.

| Player | Session picker | Volume | Speakers |
|---|---|---|---|
| <img src="docs/images/stopwatch-player.svg" width="180" alt="Player screen: session name, title, artist and transport buttons"> | <img src="docs/images/stopwatch-picker.svg" width="180" alt="Session picker: the current session and another one that is playing"> | <img src="docs/images/stopwatch-volume.svg" width="180" alt="Volume screen: ring, session volume 35, minus and plus buttons"> | <img src="docs/images/stopwatch-speakers.svg" width="180" alt="Speakers screen: four rooms, two of them in the session"> |

Mock-ups drawn from the firmware's layout, not photos of the device. The session picker is not a fourth screen; it opens on top of the Player.

| Screen | Shows | Touch |
|---|---|---|
| Player | Session name, title, artist | Tap play/pause, previous or next |
| Volume | Volume of the whole session | Tap − or + for one step; hold to keep stepping |
| Speakers | All rooms, with the ones in the session marked | Tap a room to add it to or remove it from the session; drag to scroll |

A room that is playing something else says so on the Speakers screen; adding it stops that and pulls it into the session. The last room of a session cannot be removed. If you remove the room the watch was following, it keeps controlling the rooms that go on playing.

When another session is playing, a small arrow appears next to the session name on the Player. Tap the name to open the session picker, then tap a session to control it. Tapping the current session, swiping or pressing a button closes the picker.

Adding a room that was leading another multi-room session is a single Sonos request with no hand-over; what the rest of that session then does is up to Sonos. Observed behaviour: not yet recorded.

Button A toggles play/pause and button B cycles through the screens; verify which physical button is which on your unit. A swipe never triggers a control, and a touch that drifts off a button is ignored.

The screen dims after 10 seconds without input and switches off after 30 seconds. The first touch or button press only wakes it, and the watch returns to the Player. Connection problems appear on the Player in place of title and artist.

## Project layout

```text
platformio.ini                  pinned platform and hardware libraries
flake.nix, nix/devshell.nix     optional Nix dev shell
include/local_config.example.h  private configuration template
src/
  common/
    main.cpp                    hardware startup
    Config.h                    compile-time config fallback
    Network.h/.cpp              FreeRTOS task, Wi-Fi, SSDP, HTTP, NVS
  devices/
    sticks3/Ui.h/.cpp           M5GFX rendering, buttons, inactivity
    stopwatch/Ui.h/.cpp         touch input, navigation, inactivity
    stopwatch/Draw.h/.cpp       M5GFX rendering of each screen
    stopwatch/Layout.h          geometry of the round display
docs/images/                    README mock-ups of the StopWatch screens
lib/
  RemoteCore/src/               platform-independent SOAP, topology, sessions, metadata, touch gestures
  TinyXML2/                     vendored upstream TinyXML2 10.0.0 + license
tests/
  test_core.cpp                 fake transport and parser unit checks
  run.sh                        host compiler runner
.github/workflows/ci.yml        host tests plus firmware builds
```

Each device folder provides a `Ui` class with `Ui(Network&)`, `begin()` and `update()`. Each PlatformIO env compiles `common/` plus exactly one device folder.

The UI task uses immutable copies of published snapshots under a mutex; the worker owns all speaker, Wi-Fi and NVS operations. Commands use a bounded FreeRTOS FIFO and carry the selected room UUID so stale commands won't be applied to a newly selected room. The UI never performs HTTP. Commands older than ten seconds when dequeued are dropped; queue overflow is reported to the user. No network mutation is automatically retried after error. HTTP has connect/read timeouts, redirects remain disabled, and the SOAP response sink limits bodies to 256 KiB. TinyXML2 handles namespaces via local-name adapter, escaping, nested escaped topology/DIDL metadata, and CDATA; DTDs are rejected.

## Power management

This baseline uses display dim/off, ESP32 Wi-Fi modem sleep and disabled unused microphone/speaker/IMU initialization. While the screen is off the remote stops polling the speakers, runs the CPU at 80 MHz instead of 240 MHz, uses the deeper Wi-Fi modem sleep and checks for input every 50 ms instead of every 20 ms; waking the screen refreshes the state at once, so it can show the old state for a moment. It intentionally does **not** use deep sleep or PMIC sleep modes. That keeps the live WLAN association and reduces wake delay. Wi-Fi and ESP32 stay active, so expect limited battery life from the 250 mAh cell. Measure current on actual hardware before changing the strategy. Charge via USB-C; power off via the hardware button when not using the remote for longer periods.

## Tests

On any machine with a C++17 compiler (Linux/macOS, Windows via WSL or Git Bash with a suitable compiler):

```sh
./tests/run.sh
```

The runner compiles the same platform-independent sources and vendored TinyXML2 used by the firmware. No platform packages or Sonos hardware are needed. It checks SOAP envelopes, XML parsing, SSDP, topology, stable selection, destination routing, volume bounds, metadata decoding, HTTP failures and SOAP faults, as well as session derivation, session volume, join and leave, touch gesture recognition, volume stepping and UTF-8 clipping. CI also runs `pio run -e sticks3 -e stopwatch`.

## Hardware and protocol references

The configuration uses ESP32-S3 DevKitC as a generic target for both devices, with 8 MB OPI PSRAM and USB CDC; flash is 8 MB on the StickS3 and 16 MB on the StopWatch. This is not the older StickC or StickC Plus2 target. M5Stack's own sample configurations use this board and memory mode. M5Unified 0.3.1 and M5GFX 0.3.1 are pinned as a matching pair (0.3.x releases must be updated together) instead of silently taking newer releases. M5Unified and M5GFX officially include StickS3 support. No raw pin assumptions are required for the application buttons or display.

* [M5Stack StickS3 product specification and download mode](https://docs.m5stack.com/en/core/StickS3)
* [M5Stack StopWatch product specification and download mode](https://docs.m5stack.com/en/core/StopWatch)
* [M5Stack official M5Unit-HUB PlatformIO configurations](https://github.com/m5stack/M5Unit-HUB/blob/main/platformio.ini) (StickS3 environment)
* [M5Unified repository and supported boards](https://github.com/m5stack/M5Unified)
* [M5Unified / M5GFX compatible versions](https://github.com/m5stack/M5Unified/issues/354)
* [M5Unified releases](https://github.com/m5stack/M5Unified/releases)
* [M5GFX repository](https://github.com/m5stack/M5GFX)
* [Community Sonos service reference](https://sonos.svrooij.io/services/)
* [ZoneGroupTopology SOAP action](https://sonos.svrooij.io/services/zone-group-topology)
* [TinyXML2 10.0.0](https://github.com/leethomason/tinyxml2/tree/10.0.0)

## Known limitations / next steps

Grouping, ungrouping and session (group) volume exist on the StopWatch only; the StickS3 controls one room and its volume. Not implemented on either device: favourites, artwork, mute, per-speaker volume within a session, Wi-Fi setup portal, OTA, deep sleep, and full international-font support. Western European accented letters (Latin-1) are shown using the built-in font; other scripts appear as question marks. Long titles are clipped. Metadata may be unavailable for certain sources. No realtime event subscriptions: polling provides eventual consistency. A fixed seed is IPv4 only. A command can wait behind an outstanding HTTP poll, especially for an unreachable speaker; the UI remains responsive but this is not a hard realtime control system.

This is an initial firmware release, not a certified Sonos accessory. Test physical button mapping, display orientation, USB flashing, network operation, and power consumption on your unit before relying on it.
