# StopWatch mock screenshots in the README

## Intent

Let a README reader see the StopWatch touch UI without owning the watch. Today the screens are
described only in a table.

## Goals and non-goals

- Goal: one picture each of the Player, Volume, Speakers and session picker screens, matching
  the geometry and colours of `src/devices/stopwatch/Draw.cpp` and `Layout.h`.
- Non-goal: pixel-exact device fonts, pictures of the StickS3, automatic regeneration.
- Anti-goal: pictures that could be mistaken for photos of real hardware. They are labelled as
  mock-ups.

## Approaches

1. **Hand-written SVGs (chosen).** One SVG per screen, built from the coordinates and colours in
   the drawing code. Small, sharp on GitHub, no tooling. They do not follow later changes to the
   drawing code, and text uses a generic sans-serif font.
2. **Render the real drawing code on the host to PNG.** Pixel-accurate and regenerable, but needs
   a host build of M5GFX and stubs for `M5Unified.h` and `Network.h`. Too much machinery for four
   pictures.

## Design

- Files: `docs/images/stopwatch-player.svg`, `-volume.svg`, `-speakers.svg`, `-picker.svg`.
- Each is a 506x506 viewBox: a thin dark bezel ring around the 466x466 display, with the display
  content clipped to the circle. Coordinates inside the display are those of `Layout.h`.
- Colours are the RGB565 constants of `Draw.cpp` converted to hex.
- Sample data is made up: rooms Bedroom, Kitchen, Living Room, Office; the session is
  "Kitchen + 1". Speakers shows two session members, one room playing something else and one
  idle room. Player shows the picker arrow next to the session name. Volume shows 35.
- README: a four-column table of the images with captions at the top of "StopWatch controls",
  with a line saying they are mock-ups drawn from the firmware's layout.

## Left to the builder

Font family and exact text sizes, chosen to resemble the device's 40/28/20 px faces.
